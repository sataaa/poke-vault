// Raw DEFLATE (RFC 1951) decoding and CRC-32, for reading ROM dumps inside .zip files in
// memory. Every read is checked: damaged data gives false, never a wild access.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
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

// A streamed decode. The pull fills a buffer with up to `n` packed bytes and returns how many it
// gave (0: there are no more). The sink takes the unpacked bytes in order, in pieces, and returns
// false when it wants no more.
using InflatePull = std::function<size_t(uint8_t* buffer, size_t n)>;
using InflateSink = std::function<bool(const uint8_t* data, size_t n)>;
// Decodes raw DEFLATE data pulled from `pull` into at most `max_out` bytes handed to `sink`, keeping
// only a 64 KiB window in memory. A sink that stops the decode early is no failure. False, with the
// reason in `err`, when the data is damaged, ends early or decodes to more than `max_out`.
bool inflate_stream(const InflatePull& pull, size_t max_out, const InflateSink& sink, std::string* err);

// CRC-32 as zip uses it (reflected, polynomial 0xEDB88320). `crc` carries a running value.
uint32_t crc32(const void* data, size_t size, uint32_t crc = 0);

} // namespace pv::platform
