// Frame pixel helpers. Games publish BGRA8 (B at the lowest address); the
// renderer wants RGBA8, so the host swizzles on the CPU.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace pv::platform {

// Converts `height` rows of `width` BGRA pixels (`src_stride` bytes apart)
// into tightly packed RGBA. Alpha is forced to 255: frames are opaque.
inline void bgra_to_rgba(const uint8_t* src, uint32_t width, uint32_t height, uint32_t src_stride, uint8_t* dst) {
    for (uint32_t y = 0; y < height; y++) {
        const uint8_t* s = src + (size_t)y * src_stride;
        uint8_t* d = dst + (size_t)y * width * 4u;
        for (uint32_t x = 0; x < width; x++) {
            d[0] = s[2];
            d[1] = s[1];
            d[2] = s[0];
            d[3] = 255;
            s += 4;
            d += 4;
        }
    }
}

// The hash the GB runtime logs for --dump-frames (and pvprobe compares):
// hash = hash * 33 ^ pixel, over the BGRA pixels read as little-endian u32.
inline uint32_t frame_hash_bgra(const uint8_t* bgra, uint32_t width, uint32_t height, uint32_t stride) {
    uint32_t hash = 0;
    for (uint32_t y = 0; y < height; y++) {
        const uint8_t* row = bgra + (size_t)y * stride;
        for (uint32_t x = 0; x < width; x++) {
            uint32_t px;
            std::memcpy(&px, row + x * 4u, 4);
            hash = (hash * 33u) ^ px;
        }
    }
    return hash;
}

} // namespace pv::platform
