// Reading .zip files: the list of files inside, and the bytes of one of them, in memory.
// Stored and deflated files only; ZIP64, encryption and split archives are refused.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace pv::platform {

struct ZipEntry {
    std::string name; // as stored (UTF-8 or the old code page; only shown and compared)
    uint16_t method = 0; // 0 stored, 8 deflated
    uint16_t flags = 0;
    uint32_t crc = 0;
    uint64_t packed = 0, size = 0;
    uint64_t local_offset = 0; // of its local header
};

// The entries of a zip held in memory. False, with the reason, when it is not a zip or
// its directory is damaged.
bool zip_entries(const std::vector<uint8_t>& zip, std::vector<ZipEntry>* out, std::string* err);

// One entry's bytes, unpacked and checked against its CRC-32. At most `max_size` bytes.
bool zip_read(const std::vector<uint8_t>& zip, const ZipEntry& e, uint64_t max_size, std::vector<uint8_t>* out, std::string* err,
              const std::atomic<bool>* cancel = nullptr);

// The same, read from the zip file `path` without reading the rest of it: the end record, then
// the directory.
bool zip_entries_file(const std::filesystem::path& path, std::vector<ZipEntry>* out, std::string* err);

// One entry of the zip file `path`, unpacked and checked against its CRC-32: only its own packed
// bytes are read. At most `max_size` bytes.
bool zip_read_entry(const std::filesystem::path& path, const ZipEntry& e, uint64_t max_size, std::vector<uint8_t>* out,
                    std::string* err, const std::atomic<bool>* cancel = nullptr);

// The first `n` bytes of one entry of the zip file `path` (a header to look at), unpacking no more
// than that. Not checked against the CRC-32 (that needs the whole file).
bool zip_read_head(const std::filesystem::path& path, const ZipEntry& e, size_t n, std::vector<uint8_t>* out, std::string* err);

// One entry of the zip file `path`, handed to `sink` in order as it is unpacked (see inflate_stream):
// only a read buffer and the decoder's window are in memory. The sink may stop it early; read to its
// end, the entry is checked against its CRC-32.
bool zip_stream_entry(const std::filesystem::path& path, const ZipEntry& e,
                      const std::function<bool(const uint8_t* data, size_t n)>& sink, std::string* err);

// The bytes of the entry called `name` in the zip file `path`.
bool zip_read_file(const std::filesystem::path& path, const std::string& name, uint64_t max_size, std::vector<uint8_t>* out,
                   std::string* err);

} // namespace pv::platform
