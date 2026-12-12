#include "Zip.hpp"

#include "Fs.hpp"
#include "Inflate.hpp"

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

bool zip_entries(const std::vector<uint8_t>& zip, std::vector<ZipEntry>* out, std::string* err) {
    out->clear();
    // The end record is in the last 22 + 65535 bytes (its comment can be that long).
    if (zip.size() < 22) return fail(err, "too small for a zip");
    size_t end = SIZE_MAX;
    const size_t lowest = zip.size() > 22 + 65535 ? zip.size() - 22 - 65535 : 0;
    for (size_t at = zip.size() - 22 + 1; at-- > lowest;)
        if (u32(zip, at) == 0x06054b50 && at + 22 + u16(zip, at + 20) == zip.size()) {
            end = at;
            break;
        }
    if (end == SIZE_MAX) return fail(err, "no zip directory");
    if (u16(zip, end + 4) != 0 || u16(zip, end + 6) != 0) return fail(err, "a split zip");
    const uint16_t count = u16(zip, end + 10);
    const uint32_t dir_size = u32(zip, end + 12), dir_at = u32(zip, end + 16);
    if (count == 0xFFFF || dir_size == 0xFFFFFFFF || dir_at == 0xFFFFFFFF) return fail(err, "a ZIP64 file");
    if ((uint64_t)dir_at + dir_size > end) return fail(err, "the zip directory lies outside the file");
    size_t at = dir_at;
    for (uint16_t i = 0; i < count; i++) {
        if (at + 46 > end || u32(zip, at) != 0x02014b50) return fail(err, "a damaged zip directory");
        ZipEntry e;
        e.flags = u16(zip, at + 8);
        e.method = u16(zip, at + 10);
        e.crc = u32(zip, at + 16);
        e.packed = u32(zip, at + 20);
        e.size = u32(zip, at + 24);
        const uint16_t name_len = u16(zip, at + 28), extra_len = u16(zip, at + 30), comment_len = u16(zip, at + 32);
        e.local_offset = u32(zip, at + 42);
        if (at + 46 + name_len + extra_len + comment_len > end) return fail(err, "a damaged zip directory");
        e.name.assign((const char*)zip.data() + at + 46, name_len);
        if (e.packed == 0xFFFFFFFF || e.size == 0xFFFFFFFF || e.local_offset == 0xFFFFFFFF) return fail(err, "a ZIP64 file");
        at += 46 + name_len + extra_len + comment_len;
        out->push_back(std::move(e));
    }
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
    bool ok = false;
    const std::vector<uint8_t> zip = read_bytes(path, &ok);
    if (!ok) return fail(err, "cannot read the file");
    std::vector<ZipEntry> entries;
    if (!zip_entries(zip, &entries, err)) return false;
    for (const ZipEntry& e : entries)
        if (e.name == name) return zip_read(zip, e, max_size, out, err);
    return fail(err, "the zip does not hold that file any more");
}

} // namespace pv::platform
