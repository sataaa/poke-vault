#include "NitroFs.hpp"

#include <algorithm>
#include <cstring>

namespace pv::app::nitro {

namespace {

uint16_t u16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t u32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

bool fail(std::string* err, const std::string& why) {
    if (err) *err = why;
    return false;
}

// The ROM header: where the file name and allocation tables are.
constexpr size_t kHeaderSize = 0x200, kFntAt = 0x40, kFatAt = 0x48;
constexpr uint64_t kMaxTable = 0x100000;
constexpr int kMaxTiles = 64; // a side, in tiles

// A section of a Nitro file (NCGR, NCLR): the file's magic and byte-order mark, then the first
// section's magic. The section's place, or 0.
size_t section(const uint8_t* data, size_t size, const char* file_magic, const char* section_magic) {
    if (size < 0x10 || std::memcmp(data, file_magic, 4) != 0 || u16(data + 4) != 0xFEFF) return 0;
    const size_t at = u16(data + 0xC);
    if (at < 0x10 || at + 0x20 > size || std::memcmp(data + at, section_magic, 4) != 0) return 0;
    return at;
}

} // namespace

bool find_file(const std::vector<uint8_t>& fnt, const std::vector<uint8_t>& fat, const std::string& path, Span* out,
               std::string* err) {
    if (fnt.size() < 8) return fail(err, "the file name table is damaged");
    const size_t dirs = u16(&fnt[6]); // the root's entry counts the folders
    if (!dirs || dirs * 8 > fnt.size()) return fail(err, "the file name table is damaged");
    std::vector<std::string> parts;
    for (size_t from = 0;;) {
        const size_t slash = path.find('/', from);
        parts.push_back(path.substr(from, slash == std::string::npos ? std::string::npos : slash - from));
        if (slash == std::string::npos) break;
        from = slash + 1;
    }
    size_t dir = 0;
    for (size_t i = 0; i < parts.size(); i++) {
        const bool last = i + 1 == parts.size();
        size_t p = u32(&fnt[dir * 8]);
        uint32_t id = u16(&fnt[dir * 8 + 4]);
        bool found = false;
        while (!found) {
            if (p >= fnt.size()) return fail(err, "the file name table is damaged");
            const uint8_t len = fnt[p++];
            if (!len) break;
            const size_t n = len & 0x7F;
            if (p + n > fnt.size()) return fail(err, "the file name table is damaged");
            const bool named = parts[i].size() == n && std::memcmp(&fnt[p], parts[i].data(), n) == 0;
            p += n;
            if (len & 0x80) { // a folder: its id follows
                if (p + 2 > fnt.size()) return fail(err, "the file name table is damaged");
                const uint16_t sub = u16(&fnt[p]);
                p += 2;
                if (named && !last) {
                    if (sub < 0xF000 || (size_t)(sub & 0xFFF) >= dirs) return fail(err, "the file name table is damaged");
                    dir = sub & 0xFFF;
                    found = true;
                }
            } else if (named && last) {
                found = true;
            } else {
                id++;
            }
        }
        if (!found) return fail(err, "the ROM has no " + path);
        if (last) {
            if ((size_t)id * 8 + 8 > fat.size()) return fail(err, "the file allocation table is damaged");
            const uint32_t start = u32(&fat[id * 8]), end = u32(&fat[id * 8 + 4]);
            if (end < start) return fail(err, "the file allocation table is damaged");
            *out = {start, end - start};
        }
    }
    return true;
}

bool FileReader::Part::take(uint64_t pos, const uint8_t* data, size_t n) {
    const uint64_t next = at + bytes.size();
    if (bytes.size() < size && next >= pos && next < pos + n) {
        const uint64_t until = std::min(at + size, pos + n);
        bytes.insert(bytes.end(), data + (next - pos), data + (until - pos));
    }
    return bytes.size() == size;
}

bool FileReader::fail(const std::string& why) {
    m_err = why;
    m_step = Step::Failed;
    return false;
}

bool FileReader::feed(const uint8_t* data, size_t n) {
    const uint64_t pos = m_pos;
    m_pos += n;
    for (;;) {
        switch (m_step) {
        case Step::Header: {
            m_header.size = kHeaderSize;
            if (!m_header.take(pos, data, n)) return true;
            const uint8_t* h = m_header.bytes.data();
            m_fnt = {u32(h + kFntAt), u32(h + kFntAt + 4), {}};
            m_fat = {u32(h + kFatAt), u32(h + kFatAt + 4), {}};
            if (m_fnt.size < 8 || m_fnt.size > kMaxTable || m_fat.size % 8 || m_fat.size > kMaxTable)
                return fail("the ROM header is damaged");
            if (m_fnt.at < kHeaderSize || m_fat.at < kHeaderSize) return fail("the ROM header is damaged");
            m_step = Step::Tables;
            continue;
        }
        case Step::Tables: {
            const bool names = m_fnt.take(pos, data, n), places = m_fat.take(pos, data, n);
            if (!names || !places) return true;
            Span s;
            std::string why;
            if (!find_file(m_fnt.bytes, m_fat.bytes, m_path, &s, &why)) return fail(why);
            if (s.size > m_max) return fail(m_path + " is too big");
            if (s.at < pos) return fail(m_path + " lies before the file tables");
            m_file = {s.at, s.size, {}};
            m_file.bytes.reserve((size_t)s.size);
            m_step = Step::File;
            continue;
        }
        case Step::File:
            if (!m_file.take(pos, data, n)) return true;
            m_step = Step::Done;
            return false;
        default: return false;
        }
    }
}

bool narc_files(const std::vector<uint8_t>& narc, std::vector<Span>* out) {
    out->clear();
    const uint64_t size = narc.size();
    if (size < 0x10 || std::memcmp(narc.data(), "NARC", 4) != 0) return false;
    uint64_t p = u16(&narc[0xC]);
    if (p + 12 > size || std::memcmp(&narc[p], "BTAF", 4) != 0) return false;
    const uint64_t fat_size = u32(&narc[p + 4]), count = u16(&narc[p + 8]);
    if (fat_size < 12 + 8 * count || p + fat_size > size) return false;
    const uint64_t entries = p + 12;
    p += fat_size;
    if (p + 8 > size || std::memcmp(&narc[p], "BTNF", 4) != 0) return false;
    p += u32(&narc[p + 4]);
    if (p + 8 > size || std::memcmp(&narc[p], "GMIF", 4) != 0) return false;
    const uint64_t images = p + 8, images_size = u32(&narc[p + 4]);
    if (images_size < 8 || p + images_size > size) return false;
    for (uint64_t i = 0; i < count; i++) {
        const uint32_t a = u32(&narc[entries + i * 8]), b = u32(&narc[entries + i * 8 + 4]);
        if (b < a || b > images_size - 8) {
            out->clear();
            return false;
        }
        out->push_back({images + a, (uint64_t)(b - a)});
    }
    return true;
}

bool decompress_lz11(const uint8_t* data, size_t size, size_t max_out, std::vector<uint8_t>* out) {
    out->clear();
    if (size < 4 || data[0] != 0x11) return false;
    size_t want = (size_t)data[1] | (size_t)data[2] << 8 | (size_t)data[3] << 16, at = 4;
    if (!want) { // a larger size follows
        if (size < 8) return false;
        want = u32(data + 4);
        at = 8;
    }
    if (want > max_out) return false;
    out->reserve(want);
    while (out->size() < want) {
        if (at >= size) return false;
        const uint8_t flags = data[at++];
        for (int b = 7; b >= 0 && out->size() < want; b--) {
            if (!((flags >> b) & 1)) {
                if (at >= size) return false;
                out->push_back(data[at++]);
                continue;
            }
            if (at >= size) return false;
            const int kind = data[at] >> 4;
            const size_t need = kind == 0 ? 3 : kind == 1 ? 4 : 2;
            if (size - at < need) return false;
            const uint8_t* c = data + at;
            size_t length, back;
            if (kind == 0) {
                length = ((size_t)(c[0] & 0xF) << 4 | c[1] >> 4) + 0x11;
                back = ((size_t)(c[1] & 0xF) << 8 | c[2]) + 1;
            } else if (kind == 1) {
                length = ((size_t)(c[0] & 0xF) << 12 | (size_t)c[1] << 4 | c[2] >> 4) + 0x111;
                back = ((size_t)(c[2] & 0xF) << 8 | c[3]) + 1;
            } else {
                length = (size_t)kind + 1;
                back = ((size_t)(c[0] & 0xF) << 8 | c[1]) + 1;
            }
            at += need;
            if (back > out->size() || length > want - out->size()) return false;
            for (size_t i = 0; i < length; i++) out->push_back((*out)[out->size() - back]);
        }
    }
    return true;
}

int Tiles::at(int x, int y) const {
    const int w = width * 8, h = height * 8;
    if (x < 0 || y < 0 || x >= w || y >= h) return 0;
    const size_t i = scanned ? ((size_t)y * w + x) / 2 : (size_t)(y / 8 * width + x / 8) * 32 + (y % 8) * 4 + (x % 8) / 2;
    return x % 2 ? data[i] >> 4 : data[i] & 0x0F;
}

bool read_ncgr(const uint8_t* data, size_t size, Tiles* out) {
    const size_t s = section(data, size, "RGCN", "RAHC");
    if (!s) return false;
    const int height = u16(data + s + 8), width = u16(data + s + 0xA);
    const uint32_t depth = u32(data + s + 0xC), scanned = u32(data + s + 0x14);
    const uint64_t bytes = u32(data + s + 0x18), from = (uint64_t)s + 8 + u32(data + s + 0x1C);
    const uint64_t need = (uint64_t)width * height * 32;
    if (depth != 3 || width < 1 || height < 1 || width > kMaxTiles || height > kMaxTiles || scanned > 1 ||
        bytes < need || from + need > size)
        return false;
    out->width = width;
    out->height = height;
    out->scanned = scanned == 1;
    out->data.assign(data + from, data + from + need);
    return true;
}

bool read_nclr(const uint8_t* data, size_t size, std::array<Rgb, 16>* out) {
    const size_t s = section(data, size, "RLCN", "TTLP");
    if (!s) return false;
    const uint64_t bytes = u32(data + s + 0x10), from = (uint64_t)s + 8 + u32(data + s + 0x14);
    if (bytes < 32 || from + 32 > size) return false;
    for (int c = 0; c < 16; c++) {
        const int v = u16(data + from + c * 2);
        for (int i = 0; i < 3; i++) (*out)[c][i] = (uint8_t)(((v >> (5 * i)) & 31) * 255 / 31);
    }
    return true;
}

void unscramble(std::vector<uint8_t>* data, bool from_end) {
    const size_t words = data->size() / 2;
    if (!words) return;
    uint8_t* p = data->data();
    uint32_t seed = u16(p + (from_end ? (words - 1) * 2 : 0));
    for (size_t k = 0; k < words; k++) {
        uint8_t* w = p + (from_end ? words - 1 - k : k) * 2;
        const uint16_t v = (uint16_t)(u16(w) ^ (seed & 0xFFFF));
        w[0] = (uint8_t)v;
        w[1] = (uint8_t)(v >> 8);
        seed = seed * 0x41C64E6D + 0x6073;
    }
}

} // namespace pv::app::nitro
