#include "Gen2Save.hpp"

namespace pv::app::gen2 {

namespace {

// Offsets into the SRAM image (bank 1 holds the main data).
struct Offsets {
    size_t hours, minutes, seconds; // hours: 16-bit big-endian
    size_t johto, kanto;
    size_t sum_end; // inclusive
    size_t sum;     // 16-bit little-endian
    size_t check2;
    size_t caught; // Pokédex caught flags: 32 bytes, bit n-1 = species n
};
constexpr size_t kSumStart = kPlayerData;
constexpr size_t kCheck1 = 0x2008;
constexpr uint8_t kCheckValue1 = 0x63, kCheckValue2 = 0x7F;
constexpr Offsets kGoldSilver = {0x2053, 0x2055, 0x2056, 0x23E4, 0x23E5, 0x2D68, 0x2D69, 0x2D6B, 0x2A4C};
constexpr Offsets kCrystal = {0x2052, 0x2054, 0x2055, 0x23E5, 0x23E6, 0x2B82, 0x2D0D, 0x2D0F, 0x2A27};

const Offsets& offsets(Layout l) { return l == Layout::Crystal ? kCrystal : kGoldSilver; }

// Engine .rtc: magic, version, saved time, cycle remainder, then the registers.
constexpr uint32_t kEngineMagic = 0x47525443; // "CTRG" in the file
constexpr uint32_t kEngineVersion = 1;
constexpr size_t kEngineTime = 8, kEngineRegisters = 24;
constexpr size_t kRegisters = 10; // s, m, h, dl, dh, then the same five latched
constexpr size_t kBlockTime = kRegisters * 4;

void put_le(uint8_t* p, uint64_t v, size_t n) {
    for (size_t i = 0; i < n; i++) p[i] = (uint8_t)(v >> (8 * i));
}

uint64_t get_le(const uint8_t* p, size_t n) {
    uint64_t v = 0;
    for (size_t i = 0; i < n; i++) v |= (uint64_t)p[i] << (8 * i);
    return v;
}

bool fits(const std::vector<uint8_t>& d, Layout l) {
    const Offsets& o = offsets(l);
    return d[kCheck1] == kCheckValue1 && d[o.check2] == kCheckValue2 && checksum(d.data(), l) == get_le(&d[o.sum], 2);
}

} // namespace

size_t caught_offset(Layout layout) { return offsets(layout).caught; }

uint16_t checksum(const uint8_t* sram, Layout layout) {
    uint16_t sum = 0;
    for (size_t i = kSumStart; i <= offsets(layout).sum_end; i++) sum = (uint16_t)(sum + sram[i]);
    return sum;
}

Layout detect(const std::vector<uint8_t>& sram) {
    if (sram.size() != kSramSize) return Layout::None;
    if (fits(sram, Layout::GoldSilver)) return Layout::GoldSilver;
    if (fits(sram, Layout::Crystal)) return Layout::Crystal;
    return Layout::None;
}

bool parse(const std::vector<uint8_t>& sram, gen1::Info* out) {
    const Layout l = detect(sram);
    if (l == Layout::None) return false;
    const Offsets& o = offsets(l);
    const uint8_t* d = sram.data();
    out->name = gen1::decode_name(d + kPlayerName, gen1::kPlayerNameLength); // same character set as Gen 1
    out->badges = 0;
    for (uint32_t b = (uint32_t)(d[o.johto] | d[o.kanto] << 8); b; b &= b - 1) out->badges++;
    out->hours = d[o.hours] << 8 | d[o.hours + 1];
    out->minutes = d[o.minutes];
    out->seconds = d[o.seconds];
    out->owned = gen1::read_owned(d + o.caught, 251);
    return true;
}

bool never_saved(const std::vector<uint8_t>& sram) {
    if (sram.size() != kSramSize) return false;
    for (size_t i = kCheck1; i <= kCrystal.sum_end; i++)
        if (sram[i] != sram[kCheck1]) return false;
    return true;
}

bool split(const std::vector<uint8_t>& file, std::vector<uint8_t>* sram, std::vector<uint8_t>* block) {
    const size_t extra = file.size() - kSramSize;
    if (file.size() < kSramSize || (extra != 0 && extra != kShortClockBlockSize && extra != kClockBlockSize)) return false;
    sram->assign(file.begin(), file.begin() + kSramSize);
    block->assign(file.begin() + kSramSize, file.end());
    if (extra) block->resize(kClockBlockSize, 0); // a u32 time becomes a u64 one
    return true;
}

bool engine_from_block(const std::vector<uint8_t>& block, std::vector<uint8_t>* rtc) {
    if (block.size() != kClockBlockSize) return false;
    rtc->assign(kEngineClockSize, 0);
    put_le(rtc->data(), kEngineMagic, 4);
    put_le(rtc->data() + 4, kEngineVersion, 4);
    put_le(rtc->data() + kEngineTime, get_le(&block[kBlockTime], 8), 8);
    for (size_t i = 0; i < kRegisters; i++) (*rtc)[kEngineRegisters + i] = block[i * 4];
    return true;
}

bool block_from_engine(const std::vector<uint8_t>& rtc, std::vector<uint8_t>* block) {
    if (rtc.size() != kEngineClockSize || get_le(&rtc[0], 4) != kEngineMagic || get_le(&rtc[4], 4) != kEngineVersion)
        return false;
    block->assign(kClockBlockSize, 0);
    for (size_t i = 0; i < kRegisters; i++) (*block)[i * 4] = rtc[kEngineRegisters + i];
    put_le(&(*block)[kBlockTime], get_le(&rtc[kEngineTime], 8), 8);
    return true;
}

bool read_block(const std::vector<uint8_t>& block, BlockClock* out) {
    if (block.size() != kClockBlockSize) return false;
    const uint8_t dh = block[16];
    const int64_t days = block[12] | (dh & 1) << 8;
    out->halted = (dh & 0x40) != 0;
    out->carry = (dh & 0x80) != 0;
    out->seconds = (block[0] & 63) + 60 * (int64_t)(block[4] & 63) + 3600 * (int64_t)(block[8] & 31) + kDay * days;
    out->timestamp = get_le(&block[kBlockTime], 8);
    return true;
}

std::vector<uint8_t> make_block(int64_t seconds, bool halted, uint64_t timestamp) {
    if (seconds < 0) seconds = 0;
    int64_t days = seconds / kDay;
    const bool carry = days > 511;
    days %= 512;
    const int64_t rest = seconds % kDay;
    const uint8_t regs[5] = {(uint8_t)(rest % 60), (uint8_t)(rest / 60 % 60), (uint8_t)(rest / 3600),
                             (uint8_t)(days & 0xFF),
                             (uint8_t)((days >> 8) | (halted ? 0x40 : 0) | (carry ? 0x80 : 0))};
    std::vector<uint8_t> block(kClockBlockSize, 0);
    for (size_t i = 0; i < 5; i++) block[i * 4] = block[(i + 5) * 4] = regs[i];
    put_le(&block[kBlockTime], timestamp, 8);
    return block;
}

bool gambatte_from_block(const std::vector<uint8_t>& block, int64_t now, std::vector<uint8_t>* rtc) {
    BlockClock c;
    if (!read_block(block, &c)) return false;
    int64_t value = c.seconds + (c.carry ? 512 * kDay : 0);
    // Moved on by the time since the block was written, unless halted, or its timestamp is
    // missing (0), later than now, or too old to be a time anyone saved at.
    constexpr uint64_t kOldest = (uint64_t)1 << 40;
    if (!c.halted && c.timestamp != 0 && now > 0 && c.timestamp < (uint64_t)now &&
        (uint64_t)now - c.timestamp <= kOldest)
        value += (int64_t)((uint64_t)now - c.timestamp);
    rtc->assign(kGambatteClockSize, 0);
    put_le(rtc->data(), (uint64_t)(now - value), 8);
    return true;
}

bool block_from_gambatte(const std::vector<uint8_t>& rtc, int64_t now, std::vector<uint8_t>* block) {
    if (rtc.size() != kGambatteClockSize) return false;
    const int64_t base = (int64_t)get_le(rtc.data(), 8);
    constexpr int64_t kLongest = (int64_t)1 << 40; // a base this old is not a clock anyone set
    const int64_t t = base >= now ? 0 : base < now - kLongest ? kLongest : now - base;
    *block = make_block(t, false, (uint64_t)now);
    return true;
}

bool block_from_clock_file(const std::vector<uint8_t>& rtc, int64_t now, std::vector<uint8_t>* block) {
    if (rtc.size() == kGambatteClockSize) return block_from_gambatte(rtc, now, block);
    return block_from_engine(rtc, block);
}

} // namespace pv::app::gen2
