// Raw DEFLATE (RFC 1951) decoding and CRC-32, for reading ROM dumps inside .zip files in
// memory. Every read is checked: damaged data gives false, never a wild access.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pv::platform {

// Decodes `size` bytes of raw DEFLATE data into exactly `expected` bytes. False, with the
// reason in `err`, when the data is damaged, ends early, decodes to another size, or `cancel`
// is set.
bool inflate_raw(const uint8_t* data, size_t size, size_t expected, std::vector<uint8_t>* out, std::string* err,
                 const std::atomic<bool>* cancel = nullptr);

// The first `n` bytes (fewer when the data decodes to less) of raw DEFLATE data; the rest is not
// decoded. `size` may be only the start of the data, enough for those bytes.
bool inflate_head(const uint8_t* data, size_t size, size_t n, std::vector<uint8_t>* out, std::string* err);

// CRC-32 as zip uses it (reflected, polynomial 0xEDB88320). `crc` carries a running value.
uint32_t crc32(const void* data, size_t size, uint32_t crc = 0);

} // namespace pv::platform
