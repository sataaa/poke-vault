#include "Gen3Save.hpp"

#include <algorithm>

namespace pv::app::gen3 {

namespace {

constexpr int kSlotSectors = 14;
constexpr size_t kIdAt = 0xFF4, kChecksumAt = 0xFF6, kSignatureAt = 0xFF8, kCounterAt = 0xFFC;
constexpr size_t kGameCodeAt = 0xAC; // in the trainer section: 0 Ruby/Sapphire, 1 FireRed/LeafGreen, else Emerald's key
constexpr size_t kNameAt = 0x00, kHoursAt = 0x0E, kMinutesAt = 0x10, kSecondsAt = 0x11;

uint16_t u16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t u32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// How many bytes of each of the 14 sectors of a copy the game sums, by sector id: its own sizes
// of the data kept there (the trainer block in sector 0; the rest of the game's state in 1-4; the
// boxes in 5-13), as the save editors and the decompilations of the games have them.
size_t size_of(Layout l, int id) {
    if (id == 0) return l == Layout::RubySapphire ? 0x890 : l == Layout::Emerald ? 0xF2C : 0xF24;
    if (id == 4) return l == Layout::RubySapphire ? 0xC40 : l == Layout::Emerald ? 0xF08 : 0xEE8;
    if (id == 13) return 0x7D0;
    return 0xF80;
}

struct Slot {
    const uint8_t* trainer = nullptr; // sector 0 of the newest whole copy
    Layout layout = Layout::None;
    uint32_t counter = 0;
    const uint8_t* sectors[kSlotSectors] = {};
};

// Copy `slot` (0 or 1) as `l`'s: whole when its 14 sectors carry the signature, ids 0-13 each
// once, one save counter, and their checksums.
bool whole_copy(const std::vector<uint8_t>& flash, int slot, Layout l, Slot* out) {
    const uint8_t* by_id[kSlotSectors] = {};
    uint32_t counter = 0;
    for (int i = 0; i < kSlotSectors; i++) {
        const uint8_t* s = flash.data() + (size_t)(slot * kSlotSectors + i) * kSectorSize;
        const int id = u16(s + kIdAt);
        if (u32(s + kSignatureAt) != kSectorSignature || id >= kSlotSectors || by_id[id]) return false;
        if (i == 0) counter = u32(s + kCounterAt);
        else if (u32(s + kCounterAt) != counter) return false;
        if (sector_checksum(s, size_of(l, id)) != u16(s + kChecksumAt)) return false;
        by_id[id] = s;
    }
    *out = {by_id[0], l, counter};
    std::copy(std::begin(by_id), std::end(by_id), out->sectors);
    return true;
}

// Copy `slot` as whichever game's it checks out as. When more than one game's sizes fit (bytes
// past the shorter size can sum to nothing), the game code at 0xAC decides among them: 0 Ruby and
// Sapphire, 1 FireRed and LeafGreen, anything else Emerald's key (which can also be 0 or 1, so it
// only breaks ties).
bool read_copy(const std::vector<uint8_t>& flash, int slot, Slot* out) {
    Slot fits[3];
    int n = 0;
    for (Layout l : {Layout::RubySapphire, Layout::Emerald, Layout::FireRedLeafGreen})
        if (whole_copy(flash, slot, l, &fits[n])) n++;
    if (n == 0) return false;
    *out = fits[0];
    if (n > 1) {
        const uint32_t code = u32(fits[0].trainer + kGameCodeAt);
        const Layout want = code == 0 ? Layout::RubySapphire : code == 1 ? Layout::FireRedLeafGreen : Layout::Emerald;
        for (int i = 0; i < n; i++)
            if (fits[i].layout == want) *out = fits[i];
    }
    return true;
}

// The newest whole copy, as the game picks it: the higher counter (across the wrap from
// 0xFFFFFFFF to 0), the second copy on a tie.
Slot newest_copy(const std::vector<uint8_t>& flash) {
    Slot a, b;
    if (flash.size() != kFlashSize) return {};
    const bool ok_a = read_copy(flash, 0, &a), ok_b = read_copy(flash, 1, &b);
    if (ok_a && ok_b) {
        if (a.counter == 0xFFFFFFFFu && b.counter == 0) return b;
        if (b.counter == 0xFFFFFFFFu && a.counter == 0) return a;
        return a.counter > b.counter ? a : b;
    }
    return ok_a ? a : ok_b ? b : Slot{};
}

// The game's English characters; anything else becomes '?'.
std::string decode(const uint8_t* p, size_t n) {
    std::string out;
    for (size_t i = 0; i < n && p[i] != 0xFF; i++) {
        const uint8_t c = p[i];
        if (c >= 0xBB && c <= 0xD4) out += (char)('A' + c - 0xBB);
        else if (c >= 0xD5 && c <= 0xEE) out += (char)('a' + c - 0xD5);
        else if (c >= 0xA1 && c <= 0xAA) out += (char)('0' + c - 0xA1);
        else if (c == 0x00) out += ' ';
        else if (c == 0xAB) out += '!';
        else if (c == 0xAC) out += '?';
        else if (c == 0xAD) out += '.';
        else if (c == 0xAE) out += '-';
        else if (c == 0xB0) out += "\xE2\x80\xA6"; // …
        else if (c == 0xB4) out += '\'';
        else if (c == 0xB5) out += "\xE2\x99\x82"; // ♂
        else if (c == 0xB6) out += "\xE2\x99\x80"; // ♀
        else if (c == 0xB8) out += ',';
        else if (c == 0xBA) out += '/';
        else out += '?';
    }
    return out;
}

bool bcd(uint8_t b, int lo, int hi, int* out) {
    if ((b & 0x0F) > 9 || (b >> 4) > 9) return false;
    const int v = (b >> 4) * 10 + (b & 0x0F);
    if (v < lo || v > hi) return false;
    *out = v;
    return true;
}

uint8_t to_bcd(int v) { return (uint8_t)((v / 10) << 4 | (v % 10)); }

// The Pokédex in the trainer section at 0x18: 16 bytes, then the owned flags (52 bytes), one bit per
// species in National order, species 1 in bit 0. The same place in every Gen 3 game.
constexpr size_t kOwnedAt = 0x28;
constexpr int kSpecies = 386;

gen1::OwnedSet owned_flags(const uint8_t* trainer) { return gen1::read_owned(trainer + kOwnedAt, kSpecies); }

} // namespace

size_t sector_size(Layout layout, int id) { return layout == Layout::None || id < 0 || id >= kSlotSectors ? 0 : size_of(layout, id); }

uint16_t sector_checksum(const uint8_t* data, size_t size) {
    uint32_t sum = 0;
    for (size_t i = 0; i + 4 <= size; i += 4) sum += u32(data + i);
    return (uint16_t)((sum >> 16) + sum);
}

Layout detect(const std::vector<uint8_t>& flash) { return newest_copy(flash).layout; }

bool parse(const std::vector<uint8_t>& flash, gen1::Info* out) {
    const Slot c = newest_copy(flash);
    if (!c.trainer) return false;
    const uint8_t* t = c.trainer;
    *out = gen1::Info{};
    out->name = decode(t + kNameAt, 7);
    out->hours = u16(t + kHoursAt);
    out->minutes = std::min<int>(t[kMinutesAt], 59);
    out->seconds = std::min<int>(t[kSecondsAt], 59);
    out->owned = owned_flags(t);
    return true;
}

int owned_count(const std::vector<uint8_t>& flash) {
    const Slot c = newest_copy(flash);
    return c.trainer ? (int)owned_flags(c.trainer).count() : -1;
}

int national_dex(const std::vector<uint8_t>& flash) {
    const Slot c = newest_copy(flash);
    if (!c.trainer) return -1;
    // The Pokédex's third byte (0x1A): 0xDA once the National Pokédex is had.
    constexpr size_t kNationalAt = 0x1A;
    constexpr uint8_t kNational = 0xDA;
    return c.trainer[kNationalAt] == kNational ? 1 : 0;
}

MysteryGift mystery_gift(const std::vector<uint8_t>& flash) {
    MysteryGift g;
    const Slot c = newest_copy(flash);
    const bool emerald = c.layout == Layout::Emerald;
    if (!c.trainer || (!emerald && c.layout != Layout::FireRedLeafGreen)) return g;
    // The game's second block lies in sectors 1 to 4, 0xF80 bytes in each.
    constexpr size_t kPart = 0xF80;
    auto at = [&](size_t offset) { return c.sectors[1 + offset / kPart][offset % kPart]; };
    const size_t flags = emerald ? 0x1270 : 0xEE0;
    auto flag = [&](size_t n) { return (at(flags + n / 8) >> (n % 8) & 1) != 0; };
    // The Wonder Card follows the Wonder News (4 + 444 bytes) and its own checksum, 0 without a card.
    const size_t sum = (emerald ? 0x322C : 0x3120) + 448;
    auto word = [&](size_t offset) { return (uint32_t)(at(offset) | at(offset + 1) << 8); };
    g.there = true;
    g.unlocked = flag(emerald ? 0x8DB : 0x839);
    if (word(sum) != 0 || word(sum + 2) != 0) g.card = (int)word(sum + 4);
    g.aurora_ticket = flag(emerald ? 0x13A : 0x2A7);
    return g;
}

bool never_saved(const std::vector<uint8_t>& flash) {
    return flash.empty() || std::all_of(flash.begin(), flash.end(), [&](uint8_t b) { return b == flash[0]; });
}

bool split(const std::vector<uint8_t>& file, std::vector<uint8_t>* flash, std::vector<uint8_t>* footer) {
    if (file.size() != kFlashSize && file.size() != kFlashSize + kClockFooterSize) return false;
    flash->assign(file.begin(), file.begin() + kFlashSize);
    footer->assign(file.begin() + kFlashSize, file.end());
    return true;
}

bool read_footer(const std::vector<uint8_t>& f, Clock* out) {
    if (f.size() != kClockFooterSize) return false;
    Clock c;
    if (!bcd(f[0], 0, 99, &c.year) || !bcd(f[1], 1, 12, &c.month) || !bcd(f[2], 1, 31, &c.day) ||
        !bcd(f[3], 0, 6, &c.weekday) || !bcd((uint8_t)(f[4] & 0x3F), 0, 23, &c.hour) || !bcd(f[5], 0, 59, &c.minute) ||
        !bcd(f[6], 0, 59, &c.second))
        return false;
    c.control = f[7];
    uint64_t t = 0;
    for (int i = 7; i >= 0; i--) t = t << 8 | f[8 + i];
    c.latched = (int64_t)t;
    if (out) *out = c;
    return true;
}

std::vector<uint8_t> footer_at(int64_t unix_time, const std::tm& local) {
    std::vector<uint8_t> f(kClockFooterSize, 0);
    f[0] = to_bcd(std::clamp(local.tm_year - 100, 0, 99));
    f[1] = to_bcd(std::clamp(local.tm_mon + 1, 1, 12));
    f[2] = to_bcd(std::clamp(local.tm_mday, 1, 31));
    f[3] = to_bcd(std::clamp(local.tm_wday, 0, 6));
    f[4] = to_bcd(std::clamp(local.tm_hour, 0, 23));
    f[5] = to_bcd(std::clamp(local.tm_min, 0, 59));
    f[6] = to_bcd(std::clamp(local.tm_sec, 0, 59));
    f[7] = 0x40;
    const uint64_t t = (uint64_t)unix_time;
    for (int i = 0; i < 8; i++) f[8 + i] = (uint8_t)(t >> (8 * i));
    return f;
}

} // namespace pv::app::gen3
