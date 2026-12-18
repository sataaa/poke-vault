#include "Zip.hpp"

#include "Fs.hpp"
#include "Inflate.hpp"

#include <algorithm>
#include <fstream>

namespace pv::platform {

namespace {

uint16_t u16(const std::vector<uint8_t>& b, size_t at) { return (uint16_t)(b[at] | b[at + 1] << 8); }
uint32_t u32(const std::vector<uint8_t>& b, size_t at) {
    return (uint32_t)b[at] | (uint32_t)b[at + 1] << 8 | (uint32_t)b[at + 2] << 16 | (uint32_t)b[at + 3] << 24;
}

bool fail(std::string* err, const char* why) {
    if (err) *err = why;
    return false;
}

} // namespace

namespace {

// The end record in `tail`, the last bytes of a zip of `file_size` bytes: the directory's entry
// count, size and offset.
bool end_record(const std::vector<uint8_t>& tail, uint64_t file_size, uint16_t* count, uint32_t* dir_size, uint32_t* dir_at,
                std::string* err) {
    // The end record is in the last 22 + 65535 bytes (its comment can be that long).
    if (tail.size() < 22) return fail(err, "too small for a zip");
    size_t end = SIZE_MAX;
    const size_t lowest = tail.size() > 22 + 65535 ? tail.size() - 22 - 65535 : 0;
    for (size_t at = tail.size() - 22 + 1; at-- > lowest;)
        if (u32(tail, at) == 0x06054b50 && at + 22 + u16(tail, at + 20) == tail.size()) {
            end = at;
            break;
        }
    if (end == SIZE_MAX) return fail(err, "no zip directory");
    if (u16(tail, end + 4) != 0 || u16(tail, end + 6) != 0) return fail(err, "a split zip");
    *count = u16(tail, end + 10);
    *dir_size = u32(tail, end + 12);
    *dir_at = u32(tail, end + 16);
    if (*count == 0xFFFF || *dir_size == 0xFFFFFFFF || *dir_at == 0xFFFFFFFF) return fail(err, "a ZIP64 file");
    const uint64_t end_at = file_size - (tail.size() - end);
    if ((uint64_t)*dir_at + *dir_size > end_at) return fail(err, "the zip directory lies outside the file");
    return true;
}

// The `count` entries of a directory held in `dir` from `at` up to `end`.
bool directory(const std::vector<uint8_t>& dir, size_t at, size_t end, uint16_t count, std::vector<ZipEntry>* out, std::string* err) {
    for (uint16_t i = 0; i < count; i++) {
        if (at + 46 > end || u32(dir, at) != 0x02014b50) return fail(err, "a damaged zip directory");
        ZipEntry e;
        e.flags = u16(dir, at + 8);
        e.method = u16(dir, at + 10);
        e.crc = u32(dir, at + 16);
        e.packed = u32(dir, at + 20);
        e.size = u32(dir, at + 24);
        const uint16_t name_len = u16(dir, at + 28), extra_len = u16(dir, at + 30), comment_len = u16(dir, at + 32);
        e.local_offset = u32(dir, at + 42);
        if (at + 46 + name_len + extra_len + comment_len > end) return fail(err, "a damaged zip directory");
        e.name.assign((const char*)dir.data() + at + 46, name_len);
        if (e.packed == 0xFFFFFFFF || e.size == 0xFFFFFFFF || e.local_offset == 0xFFFFFFFF) return fail(err, "a ZIP64 file");
        at += 46 + name_len + extra_len + comment_len;
        out->push_back(std::move(e));
    }
    return true;
}

// Where an entry's packed bytes start in the file, from its local header.
bool data_offset(const std::filesystem::path& path, const ZipEntry& e, uint64_t* at, std::string* err) {
    std::vector<uint8_t> local;
    if (!read_range(path, e.local_offset, 30, &local)) return fail(err, "cannot read the file");
    if (local.size() < 30 || u32(local, 0) != 0x04034b50) return fail(err, "a damaged local header");
    *at = e.local_offset + 30 + u16(local, 26) + u16(local, 28);
    return true;
}

} // namespace

bool zip_entries(const std::vector<uint8_t>& zip, std::vector<ZipEntry>* out, std::string* err) {
    out->clear();
    uint16_t count = 0;
    uint32_t dir_size = 0, dir_at = 0;
    if (!end_record(zip, zip.size(), &count, &dir_size, &dir_at, err)) return false;
    return directory(zip, dir_at, (size_t)dir_at + dir_size, count, out, err);
}

bool zip_entries_file(const std::filesystem::path& path, std::vector<ZipEntry>* out, std::string* err) {
    out->clear();
    std::error_code ec;
    const uint64_t size = std::filesystem::file_size(path, ec);
    if (ec) return fail(err, "cannot read the file");
    std::vector<uint8_t> tail;
    if (!read_tail(path, 22 + 65535, &tail)) return fail(err, "cannot read the file");
    uint16_t count = 0;
    uint32_t dir_size = 0, dir_at = 0;
    if (!end_record(tail, size, &count, &dir_size, &dir_at, err)) return false;
    std::vector<uint8_t> dir;
    if (!read_range(path, dir_at, dir_size, &dir) || dir.size() != dir_size) return fail(err, "cannot read the zip directory");
    return directory(dir, 0, dir.size(), count, out, err);
}

bool zip_read_entry(const std::filesystem::path& path, const ZipEntry& e, uint64_t max_size, std::vector<uint8_t>* out,
                    std::string* err, const std::atomic<bool>* cancel) {
    out->clear();
    if (e.flags & 1) return fail(err, "an encrypted file");
    if (e.size > max_size) return fail(err, "too big");
    uint64_t at = 0;
    if (!data_offset(path, e, &at, err)) return false;
    std::vector<uint8_t> packed;
    if (!read_range(path, at, (size_t)e.packed, &packed) || packed.size() != e.packed)
        return fail(err, "the packed data lies outside the file");
    if (e.method == 0) {
        if (e.packed != e.size) return fail(err, "a stored file of the wrong size");
        *out = std::move(packed);
    } else if (e.method == 8) {
        std::string why;
        const bool ok = inflate_raw(packed.data(), packed.size(), (size_t)e.size, out, &why, cancel);
        packed = {};
        if (!ok) {
            if (err) *err = "cannot unpack: " + why;
            return false;
        }
    } else {
        return fail(err, "packed in a way this reader does not know");
    }
    if (crc32(out->data(), out->size()) != e.crc) {
        out->clear();
        return fail(err, "its CRC-32 does not match");
    }
    return true;
}

bool zip_read_head(const std::filesystem::path& path, const ZipEntry& e, size_t n, std::vector<uint8_t>* out, std::string* err) {
    out->clear();
    if (e.flags & 1) return fail(err, "an encrypted file");
    uint64_t at = 0;
    if (!data_offset(path, e, &at, err)) return false;
    // A Huffman code is at most 15 bits a byte, plus the block headers: twice the bytes and a
    // margin always hold the first `n`.
    const uint64_t want = std::min<uint64_t>(e.packed, (uint64_t)n * 2 + 4096);
    std::vector<uint8_t> packed;
    if (!read_range(path, at, (size_t)want, &packed) || packed.size() != want) return fail(err, "the packed data lies outside the file");
    if (e.method == 0) {
        packed.resize(std::min<size_t>(packed.size(), n));
        *out = std::move(packed);
        return true;
    }
    if (e.method != 8) return fail(err, "packed in a way this reader does not know");
    std::string why;
    if (!inflate_head(packed.data(), packed.size(), std::min<size_t>(n, (size_t)e.size), out, &why)) {
        if (err) *err = "cannot unpack: " + why;
        return false;
    }
    return true;
}

bool zip_stream_entry(const std::filesystem::path& path, const ZipEntry& e,
                      const std::function<bool(const uint8_t* data, size_t n)>& sink, std::string* err) {
    if (e.flags & 1) return fail(err, "an encrypted file");
    if (e.method != 0 && e.method != 8) return fail(err, "packed in a way this reader does not know");
    uint64_t at = 0;
    if (!data_offset(path, e, &at, err)) return false;
    std::ifstream f(path, std::ios::binary);
    f.seekg((std::streamoff)at);
    if (!f) return fail(err, "cannot read the file");
    uint64_t left = e.packed;
    const InflatePull pull = [&](uint8_t* buffer, size_t n) -> size_t {
        const size_t want = (size_t)std::min<uint64_t>(left, n);
        if (!want) return 0;
        f.read((char*)buffer, (std::streamsize)want);
        const size_t got = (size_t)f.gcount();
        left -= got;
        return got;
    };
    uint64_t seen = 0;
    uint32_t crc = 0;
    bool stopped = false;
    const InflateSink checked = [&](const uint8_t* data, size_t n) {
        seen += n;
        crc = crc32(data, n, crc);
        stopped = !sink(data, n);
        return !stopped;
    };
    if (e.method == 0) {
        std::vector<uint8_t> buffer(0x100000);
        while (!stopped)
            if (const size_t got = pull(buffer.data(), buffer.size())) checked(buffer.data(), got);
            else break;
    } else {
        std::string why;
        if (!inflate_stream(pull, (size_t)e.size, checked, &why)) {
            if (err) *err = "cannot unpack: " + why;
            return false;
        }
    }
    if (stopped) return true;
    if (seen != e.size) return fail(err, "the entry ends early");
    if (crc != e.crc) return fail(err, "its CRC-32 does not match");
    return true;
}

bool zip_read(const std::vector<uint8_t>& zip, const ZipEntry& e, uint64_t max_size, std::vector<uint8_t>* out, std::string* err,
              const std::atomic<bool>* cancel) {
    out->clear();
    if (e.flags & 1) return fail(err, "an encrypted file");
    if (e.size > max_size) return fail(err, "too big");
    const uint64_t local = e.local_offset;
    if (local + 30 > zip.size() || u32(zip, (size_t)local) != 0x04034b50) return fail(err, "a damaged local header");
    const uint64_t data = local + 30 + u16(zip, (size_t)local + 26) + u16(zip, (size_t)local + 28);
    if (data + e.packed > zip.size()) return fail(err, "the packed data lies outside the file");
    const uint8_t* p = zip.data() + data;
    if (e.method == 0) {
        if (e.packed != e.size) return fail(err, "a stored file of the wrong size");
        out->assign(p, p + e.size);
    } else if (e.method == 8) {
        std::string why;
        if (!inflate_raw(p, (size_t)e.packed, (size_t)e.size, out, &why, cancel)) {
            if (err) *err = "cannot unpack: " + why;
            return false;
        }
    } else {
        return fail(err, "packed in a way this reader does not know");
    }
    if (crc32(out->data(), out->size()) != e.crc) {
        out->clear();
        return fail(err, "its CRC-32 does not match");
    }
    return true;
}

bool zip_read_file(const std::filesystem::path& path, const std::string& name, uint64_t max_size, std::vector<uint8_t>* out,
                   std::string* err) {
    std::vector<ZipEntry> entries;
    if (!zip_entries_file(path, &entries, err)) return false;
    for (const ZipEntry& e : entries)
        if (e.name == name) return zip_read_entry(path, e, max_size, out, err);
    return fail(err, "the zip does not hold that file any more");
}

} // namespace pv::platform
