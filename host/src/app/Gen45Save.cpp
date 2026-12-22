#include "Gen45Save.hpp"

#include <string>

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

// The Gen 4 copy to read: the newest whole one. False when neither is whole.
bool gen4_copy(const std::vector<uint8_t>& s, Layout layout, size_t* at) {
    const Geometry g = geometry(layout);
    const bool first = gen4_whole(s, 0, g), second = gen4_whole(s, kHalf, g);
    if (!first && !second) return false;
    *at = first ? 0 : kHalf;
    if (first && second && second_newer(&s[g.block - g.footer], &s[kHalf + g.block - g.footer], g.footer)) *at = kHalf;
    return true;
}

bool read_gen4(const std::vector<uint8_t>& s, Layout layout, gen1::OwnedSet* owned) {
    const Geometry g = geometry(layout);
    size_t at = 0;
    if (!gen4_copy(s, layout, &at)) return false;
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

// Where the trainer is, from the start of a copy. Gen 4: in the general block, the name (eight
// characters at most, then 0xFFFF), the badges (HeartGold and SoulSilver: Johto's, then Kanto's)
// and the play time (hours, 16 bits, then minutes and seconds). Gen 5: the trainer block (the name
// at 4, in UTF-16, the play time at 0x24) and the block whose fifth byte is the badges, each
// followed by its CRC-16 two bytes after its end.
struct TrainerPlace {
    size_t name = 0, badges = 0, kanto_badges = 0, time = 0; // Gen 4, in the general block
    size_t block = 0, block_size = 0, misc = 0, misc_size = 0; // Gen 5
};
TrainerPlace trainer_place(Layout layout) {
    switch (layout) {
    case Layout::DiamondPearl: return {0x64, 0x7E, 0, 0x86};
    case Layout::Platinum: return {0x68, 0x82, 0, 0x8A};
    case Layout::HeartGoldSoulSilver: return {0x64, 0x7E, 0x83, 0x86};
    case Layout::BlackWhite: return {0, 0, 0, 0, 0x19400, 0x68, 0x21200, 0xEC};
    case Layout::Black2White2: return {0, 0, 0, 0, 0x19400, 0xB0, 0x21100, 0xF0};
    case Layout::None: break;
    }
    return {};
}

int bits(uint8_t b) {
    int n = 0;
    for (; b; b &= (uint8_t)(b - 1)) n++;
    return n;
}

void put_utf8(std::string* out, uint32_t c) {
    if (c < 0x80) {
        out->push_back((char)c);
    } else if (c < 0x800) {
        out->push_back((char)(0xC0 | c >> 6));
        out->push_back((char)(0x80 | (c & 0x3F)));
    } else {
        out->push_back((char)(0xE0 | c >> 12));
        out->push_back((char)(0x80 | ((c >> 6) & 0x3F)));
        out->push_back((char)(0x80 | (c & 0x3F)));
    }
}

// A character of a Gen 5 name the app shows as it is: not a control (C0, DEL, C1), a surrogate
// half, a direction or format mark that would turn the text around, or a noncharacter.
bool gen5_shown(uint16_t c) {
    if (c < 0x20 || (c >= 0x7F && c <= 0x9F)) return false;
    if (c >= 0xD800 && c <= 0xDFFF) return false;
    if (c == 0x200E || c == 0x200F || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069)) return false;
    return c != 0xFFFE && c != 0xFFFF;
}

// A whole Gen 5 block at `at` of `size` bytes.
bool gen5_whole(const std::vector<uint8_t>& s, size_t at, size_t size) {
    return at + size + 4 <= s.size() && crc16(&s[at], size) == u16(&s[at + size + 2]);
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

std::string gen4_char(uint16_t c) {
    if (c >= 0x121 && c <= 0x12A) return std::string(1, (char)('0' + (c - 0x121)));
    if (c >= 0x12B && c <= 0x144) return std::string(1, (char)('A' + (c - 0x12B)));
    if (c >= 0x145 && c <= 0x15E) return std::string(1, (char)('a' + (c - 0x145)));
    if (c == 0x1DE) return " ";
    return "?";
}

bool read_trainer(const std::vector<uint8_t>& save, Layout layout, gen1::Info* out) {
    if (save.size() < kSaveSize || layout == Layout::None) return false;
    const TrainerPlace p = trainer_place(layout);
    gen1::Info info = *out;
    info.name.clear();
    if (gen4(layout)) {
        size_t at = 0;
        if (!gen4_copy(save, layout, &at)) return false;
        const uint8_t* b = &save[at];
        for (size_t i = 0; i < 8; i++) {
            const uint16_t c = u16(b + p.name + 2 * i);
            if (c == 0xFFFF) break;
            info.name += gen4_char(c);
        }
        info.badges = bits(b[p.badges]) + (p.kanto_badges ? bits(b[p.kanto_badges]) : 0);
        info.hours = u16(b + p.time);
        info.minutes = b[p.time + 2];
        info.seconds = b[p.time + 3];
    } else {
        const Geometry g = geometry(layout);
        bool found = false;
        for (size_t copy : {(size_t)0, g.backup}) {
            const size_t t = p.block + copy, m = p.misc + copy;
            if (!gen5_whole(save, t, p.block_size) || !gen5_whole(save, m, p.misc_size)) continue;
            for (size_t i = 0; i < 8; i++) {
                const uint16_t c = u16(&save[t + 4 + 2 * i]);
                if (c == 0xFFFF) break;
                // A lone half of a surrogate pair, or a control character, is shown as "?".
                put_utf8(&info.name, gen5_shown(c) ? c : '?');
            }
            info.badges = bits(save[m + 4]);
            info.hours = u16(&save[t + 0x24]);
            info.minutes = save[t + 0x26];
            info.seconds = save[t + 0x27];
            found = true;
            break;
        }
        if (!found) return false;
    }
    // A play time no game shows is no trainer read right (the clock stops at 999:59).
    if (info.hours > 999 || info.minutes > 59 || info.seconds > 59) return false;
    *out = std::move(info);
    return true;
}

std::vector<int> received_cards(const std::vector<uint8_t>& s, Layout layout) {
    std::vector<int> out;
    if (gen4(layout)) { // in the general block: a bit for each card number (the last is the deliveryman's)
        size_t at = 0;
        if (!gen4_copy(s, layout, &at)) return out;
        const uint8_t* b = &s[at + (layout == Layout::DiamondPearl ? 0xA6D0 : layout == Layout::Platinum ? 0xB4C0 : 0x9D3C)];
        for (int i = 0; i < 2047; i++)
            if (b[i / 8] >> (i % 8) & 1) out.push_back(i);
        return out;
    }
    if (layout == Layout::None) return out;
    // The gifts' block: a bit for each card number, the cards kept, and the seed it is all masked with.
    constexpr size_t kBlock = 0x1C800, kSize = 0xA94, kSeed = 0xA90, kFlags = 0x100;
    for (const size_t at : {kBlock, kBlock + geometry(layout).backup}) {
        if (at + kSize + 4 > s.size()) return out;
        const uint8_t* b = s.data() + at;
        if (crc16(b, kSize) != (uint16_t)(b[kSize + 2] | b[kSize + 3] << 8)) continue;
        uint32_t x = (uint32_t)b[kSeed] | (uint32_t)b[kSeed + 1] << 8 | (uint32_t)b[kSeed + 2] << 16 | (uint32_t)b[kSeed + 3] << 24;
        for (size_t i = 0; i < kFlags; i += 2) {
            x = x * 0x41C64E6Du + 0x6073u;
            const unsigned v = (unsigned)(b[i] | b[i + 1] << 8) ^ (x >> 16);
            for (int bit = 0; bit < 16; bit++)
                if (v >> bit & 1) out.push_back((int)i * 8 + bit);
        }
        return out;
    }
    return out;
}

bool mystery_gift_open(const std::vector<uint8_t>& s, Layout layout) {
    size_t at = 0;
    return !gen4(layout) || !gen4_copy(s, layout, &at) || (s[at + 72] & 1);
}

} // namespace pv::app::gen45
