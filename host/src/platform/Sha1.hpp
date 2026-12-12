// SHA-1 (FIPS 180-4), streaming. Only to tell which game a ROM dump is: the catalogue
// lists the SHA-1 of each accepted dump, as the dump lists everyone uses do.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace pv::platform {

class Sha1 {
public:
    Sha1();
    void update(const void* data, size_t size);
    std::array<uint8_t, 20> finish();
    std::string finish_hex(); // lower case

private:
    void block(const uint8_t* p);
    uint32_t m_h[5];
    uint8_t m_buf[64];
    size_t m_buf_len = 0;
    uint64_t m_total = 0;
};

std::string sha1_hex(const void* data, size_t size);

} // namespace pv::platform
