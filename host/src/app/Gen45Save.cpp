#include "Gen45Save.hpp"

namespace pv::app::gen45 {

namespace {

constexpr size_t kHalf = 0x40000; // Gen 4: the second copy
// Gen 4: the date stamp in every block footer (the international releases', then the Korean ones').
constexpr uint32_t kGen4Dates[] = {0x20060623, 0x20070903};
// Gen 4: the Pokédex starts with this word.
constexpr uint32_t kDexMagic = 0xBEEFCAFE;
constexpr uint32_t kUnwritten = 0xFFFFFFFF;

uint16_t u16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t u32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// A Gen 4 general block at `at`: its size and date in the footer, its CRC-16 and the Pokédex's mark.
bool gen4_whole(const std::vector<uint8_t>& s, size_t at, const Geometry& g) {
    if (at + g.block > s.size()) return false;
    const uint8_t* b = s.data() + at;
    const uint8_t* end = b + g.block;
    bool dated = false;
    for (uint32_t d : kGen4Dates) dated = dated || u32(end - 0x8) == d;
    return u32(end - 0xC) == g.block && dated && crc16(b, g.block - g.footer) == u16(end - 2) &&
           u32(b + g.dex) == kDexMagic;
}

// Which of two whole Gen 4 copies is newer, by the counters at the start of their footers (the
// second only in a 0x14-byte footer); a counter never written is the oldest. True: the second.
bool second_newer(const uint8_t* f1, const uint8_t* f2, size_t footer) {
    const int counters = footer >= 0x14 ? 2 : 1;
    for (int i = 0; i < counters; i++) {
        uint32_t a = u32(f1 + 4 * i), b = u32(f2 + 4 * i);
        if (a == b) continue;
        if (a == kUnwritten) return true;
        if (b == kUnwritten) return false;
        return b > a;
    }
    return false;
}

bool read_gen4(const std::vector<uint8_t>& s, Layout layout, gen1::OwnedSet* owned) {
    const Geometry g = geometry(layout);
    const bool first = gen4_whole(s, 0, g), second = gen4_whole(s, kHalf, g);
    if (!first && !second) return false;
    size_t at = first ? 0 : kHalf;
    if (first && second && second_newer(&s[g.block - g.footer], &s[kHalf + g.block - g.footer], g.footer)) at = kHalf;
    if (owned) *owned = gen1::read_owned(&s[at + g.dex + g.owned], (size_t)g.species);
    return true;
}

bool read_gen5(const std::vector<uint8_t>& s, Layout layout, gen1::OwnedSet* owned) {
    const Geometry g = geometry(layout);
    for (size_t at : {g.dex, g.dex + g.backup}) {
        if (at + g.block + 4 > s.size()) continue;
        // The CRC-16 alone: whether Gen 5's Pokédex starts with Gen 4's mark is not relied on.
        if (crc16(&s[at], g.block) != u16(&s[at + g.block + 2])) continue;
        if (owned) *owned = gen1::read_owned(&s[at + g.owned], (size_t)g.species);
        return true;
    }
    return false;
}

} // namespace

Geometry geometry(Layout layout) {
    switch (layout) {
    case Layout::DiamondPearl: return {0xC100, 0x14, 0x12DC, kHalf, 4, 493};
    case Layout::Platinum: return {0xCF2C, 0x14, 0x1328, kHalf, 4, 493};
    case Layout::HeartGoldSoulSilver: return {0xF628, 0x10, 0x12B8, kHalf, 4, 493};
    case Layout::BlackWhite: return {0x4D4, 0, 0x21600, 0x24000, 8, 649};
    case Layout::Black2White2: return {0x4DC, 0, 0x21400, 0x26000, 8, 649};
    case Layout::None: break;
    }
    return {};
}

bool gen4(Layout layout) {
    return layout == Layout::DiamondPearl || layout == Layout::Platinum || layout == Layout::HeartGoldSoulSilver;
}

uint16_t crc16(const uint8_t* data, size_t size) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < size; i++) {
        crc ^= (uint16_t)(data[i] << 8);
        for (int b = 0; b < 8; b++) crc = (uint16_t)(crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1);
    }
    return crc;
}

Layout read(const std::vector<uint8_t>& save, gen1::OwnedSet* owned) {
    if (save.size() < kSaveSize) return Layout::None;
    for (Layout l : {Layout::DiamondPearl, Layout::Platinum, Layout::HeartGoldSoulSilver})
        if (read_gen4(save, l, owned)) return l;
    for (Layout l : {Layout::Black2White2, Layout::BlackWhite})
        if (read_gen5(save, l, owned)) return l;
    return Layout::None;
}

} // namespace pv::app::gen45
