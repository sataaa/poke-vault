// SHA-256 (FIPS 180-4), streaming. Used to check every downloaded file against its pin.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace pv::platform {

class Sha256 {
public:
    Sha256();
    void update(const void* data, size_t size);
    std::array<uint8_t, 32> finish();
    std::string finish_hex(); // lower case

private:
    void block(const uint8_t* p);
    uint32_t m_h[8];
    uint8_t m_buf[64];
    size_t m_buf_len = 0;
    uint64_t m_total = 0;
};

std::string sha256_hex(const void* data, size_t size);

// The SHA-256 of a file, read in blocks. `progress` gets the bytes read so far; a set
// `cancel` stops it. Empty string when the file cannot be read or it was cancelled.
std::string sha256_file(const std::filesystem::path& p, const std::function<void(uint64_t)>& progress = {},
                        const std::atomic<bool>* cancel = nullptr);

} // namespace pv::platform
