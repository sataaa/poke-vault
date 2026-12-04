#include "Gen1Save.hpp"

namespace pv::app::gen1 {

uint8_t checksum(const uint8_t* sram) {
    uint8_t sum = 0;
    for (size_t i = kChecksumStart; i <= kChecksumEnd; i++) sum = (uint8_t)(sum + sram[i]);
    return (uint8_t)~sum;
}

Check check(const std::vector<uint8_t>& sram) {
    if (sram.size() != kSramSize) return Check::WrongSize;
    if (checksum(sram.data()) != sram[kChecksum]) return Check::BadChecksum;
    return Check::Ok;
}

bool is_blank(const std::vector<uint8_t>& sram) {
    for (uint8_t b : sram)
        if (b != sram[0]) return false;
    return true;
}

std::string decode_name(const uint8_t* p, size_t max_len) {
    std::string s;
    for (size_t i = 0; i < max_len; i++) {
        const uint8_t c = p[i];
        if (c == 0x50) break;
        if (c >= 0x80 && c <= 0x99) s += (char)('A' + (c - 0x80));
        else if (c >= 0xA0 && c <= 0xB9) s += (char)('a' + (c - 0xA0));
        else if (c >= 0xF6) s += (char)('0' + (c - 0xF6));
        else if (c == 0x7F) s += ' ';
        else if (c == 0x9A) s += '(';
        else if (c == 0x9B) s += ')';
        else if (c == 0x9C) s += ':';
        else if (c == 0x9D) s += ';';
        else if (c == 0x9E) s += '[';
        else if (c == 0x9F) s += ']';
        else if (c == 0xE0) s += '\'';
        else if (c == 0xE1) s += "PK";
        else if (c == 0xE2) s += "MN";
        else if (c == 0xF1) s += "\xC3\x97"; // ×
        else if (c == 0xF3) s += '/';
        else if (c == 0xF4) s += ',';
        else if (c == 0xE3) s += '-';
        else if (c == 0xE6) s += '?';
        else if (c == 0xE7) s += '!';
        else if (c == 0xE8) s += '.';
        else if (c == 0xEF) s += "\xE2\x99\x82"; // ♂
        else if (c == 0xF5) s += "\xE2\x99\x80"; // ♀
        else s += '?';
    }
    return s;
}

OwnedSet read_owned(const uint8_t* flags, size_t count) {
    OwnedSet s;
    for (size_t i = 0; i < count && i < s.size(); i++) s[i] = (flags[i / 8] >> (i % 8)) & 1;
    return s;
}

bool parse(const std::vector<uint8_t>& sram, Info* out) {
    if (check(sram) != Check::Ok) return false;
    const uint8_t* d = sram.data();
    out->name = decode_name(d + kPlayerName, kPlayerNameLength);
    int badges = 0;
    for (uint8_t b = d[kBadges]; b; b &= (uint8_t)(b - 1)) badges++;
    out->badges = badges;
    out->hours = d[kPlayHours];
    out->minutes = d[kPlayMinutes];
    out->seconds = d[kPlaySeconds];
    out->owned = read_owned(d + kOwned, 151);
    return true;
}

} // namespace pv::app::gen1
