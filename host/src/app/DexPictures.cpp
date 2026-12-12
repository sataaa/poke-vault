#include "DexPictures.hpp"

#include <algorithm>

#include "../platform/Fs.hpp"
#include "Pokedex.hpp"
#include "RomScan.hpp"

namespace pv::app::dex {

namespace {

constexpr size_t kBank = 0x4000;
constexpr int kBoxTiles = kPictureSize / 8;
constexpr int kUnown = 201;
// Crystal's animated pictures are the largest; the game unpacks them into one 4 KiB RAM bank.
constexpr size_t kMaxUnpacked = 0x1000;

struct Address {
    uint8_t bank;
    uint16_t addr;
    constexpr size_t offset() const { return addr < kBank ? addr : bank * kBank + (addr - kBank); }
};

struct Gen1Rom {
    const char* id;
    uint8_t sum[2]; // the global checksum at 0x14E
    Address index_to_dex, palette_ids, palettes;
    bool separate_mew; // Red and Blue keep Mew's stats and picture in bank 1
    bool sgb;          // Super Game Boy palettes, otherwise Game Boy Color ones
};
constexpr Gen1Rom kGen1Roms[] = {
    {"pokered", {0x91, 0xE6}, {0x10, 0x5024}, {0x1C, 0x65C8}, {0x1C, 0x6660}, true, true},
    {"pokeblue", {0x9D, 0x0A}, {0x10, 0x5024}, {0x1C, 0x65C8}, {0x1C, 0x6660}, true, true},
    {"pokeyellow", {0x04, 0x7C}, {0x10, 0x50B1}, {0x1C, 0x6921}, {0x1C, 0x6AF9}, false, false},
};
constexpr size_t kGen1RomSize = 0x100000;
constexpr Address kGen1Stats = {0x0E, 0x43DE}, kMewStats = {0x01, 0x425B};
constexpr size_t kGen1StatsLength = 28, kGen1IndexCount = 190;
constexpr int kMew = 151;

struct Gen2Rom {
    const char* id;
    uint8_t sum[2];
    Address pointers, unown_pointers, stats, palettes;
    bool crystal;
};
constexpr Gen2Rom kGen2Roms[] = {
    {"pokegold", {0x68, 0x2D}, {0x12, 0x4000}, {0x1F, 0x4000}, {0x14, 0x5B0B}, {0x02, 0x6D3D}, false},
    {"pokesilver", {0x0D, 0xAE}, {0x12, 0x4000}, {0x1F, 0x4000}, {0x14, 0x5B0B}, {0x02, 0x6D3D}, false},
    {"pokecrystal", {0x18, 0xD2}, {0x48, 0x4000}, {0x49, 0x4000}, {0x14, 0x5424}, {0x02, 0x68CE}, true},
};
constexpr size_t kGen2RomSize = 0x200000;
constexpr size_t kGen2StatsLength = 32;

using Rgb = std::array<uint8_t, 3>;
using Palette = std::array<Rgb, 4>;

Rgb rgb555(const uint8_t* p, bool sgb) {
    const int v = p[0] | p[1] << 8;
    Rgb c;
    for (int i = 0; i < 3; i++) {
        const int x = (v >> (5 * i)) & 31;
        c[i] = (uint8_t)(sgb ? x << 3 | x >> 2 : x * 255 / 31); // as the engine shows each mode
    }
    return c;
}

// The bytes from a banked address to the end of its bank; picture data never crosses one.
bool bank_data(const std::vector<uint8_t>& rom, int bank, int addr, const uint8_t** data, size_t* size) {
    if (addr < (int)kBank || addr >= 2 * (int)kBank || (size_t)(bank + 1) * kBank > rom.size()) return false;
    *data = rom.data() + bank * kBank + (addr - kBank);
    *size = 2 * kBank - addr;
    return true;
}

// Colours a square picture and places it in the 7x7-tile box as the games do:
// centred, rounded to the right, and standing on the bottom edge.
Picture place(const std::vector<uint8_t>& shades, int tiles, const Palette& palette) {
    Picture p;
    p.background = palette[0];
    p.rgba.resize(kPictureSize * kPictureSize * 4);
    const int w = tiles * 8, left = (kBoxTiles + 1 - tiles) / 2 * 8, top = (kBoxTiles - tiles) * 8;
    for (int y = 0; y < kPictureSize; y++)
        for (int x = 0; x < kPictureSize; x++) {
            const int sx = x - left, sy = y - top;
            const uint8_t shade = sx >= 0 && sx < w && sy >= 0 ? shades[sy * w + sx] : 0;
            uint8_t* out = &p.rgba[(y * kPictureSize + x) * 4];
            std::copy(palette[shade].begin(), palette[shade].end(), out);
            out[3] = shade ? 255 : 0;
        }
    return p;
}

class BitReader {
public:
    BitReader(const uint8_t* data, size_t size) : m_data(data), m_bits(size * 8) {}
    // After the end every bit reads as 0 and ok() is false.
    int bit() {
        if (m_at >= m_bits) {
            m_ok = false;
            return 0;
        }
        const int b = (m_data[m_at / 8] >> (7 - m_at % 8)) & 1;
        m_at++;
        return b;
    }
    int bits(int n) {
        int v = 0;
        while (n-- > 0) v = v << 1 | bit();
        return v;
    }
    bool ok() const { return m_ok; }

private:
    const uint8_t* m_data;
    size_t m_bits, m_at = 0;
    bool m_ok = true;
};

// One 1bpp plane, stored as byte columns. The data holds bit pairs, running
// down each two-pixel column: packets of literal pairs, ended by a 00 pair,
// alternate with run lengths of 00 pairs.
bool read_plane(BitReader& in, int tiles, std::vector<uint8_t>* plane) {
    const int height = tiles * 8, pairs = tiles * 4 * height;
    plane->assign((size_t)tiles * height, 0);
    bool literal = in.bit() != 0;
    for (int at = 0; at < pairs;) {
        if (literal) {
            const int pair = in.bits(2);
            if (!in.ok()) return false;
            if (pair == 0) {
                literal = false;
                continue;
            }
            const int column = at / height;
            (*plane)[(size_t)(column / 4) * height + at % height] |= (uint8_t)(pair << (6 - column % 4 * 2));
            at++;
        } else {
            int ones = 0;
            while (in.bit()) ones++;
            if (!in.ok() || ones >= 16) return false;
            const int run = (1 << (ones + 1)) - 1 + in.bits(ones + 1);
            if (!in.ok() || run > pairs - at) return false;
            at += run;
            literal = true;
        }
    }
    return true;
}

// Along each row, a 1 switches between black and white.
void undo_delta(std::vector<uint8_t>* plane, int tiles) {
    const int height = tiles * 8;
    for (int y = 0; y < height; y++) {
        int last = 0;
        for (int t = 0; t < tiles; t++) {
            uint8_t& b = (*plane)[(size_t)t * height + y];
            int v = 0;
            for (int i = 7; i >= 0; i--) {
                last ^= (b >> i) & 1;
                v = v << 1 | last;
            }
            b = (uint8_t)v;
        }
    }
}

bool decode_gen1(const Gen1Rom& r, const std::vector<uint8_t>& rom, std::vector<Picture>* out, std::string* err) {
    const uint8_t* order = &rom[r.index_to_dex.offset()];
    for (int n = 1; n <= kGen1Size; n++) {
        const std::string where = "picture " + std::to_string(n);
        const bool mew = r.separate_mew && n == kMew;
        const uint8_t* stats = mew ? &rom[kMewStats.offset()] : &rom[kGen1Stats.offset() + (n - 1) * kGen1StatsLength];
        const int tiles = stats[10] & 0x0F;
        const int index = (int)(std::find(order, order + kGen1IndexCount, (uint8_t)n) - order) + 1;
        if (index > (int)kGen1IndexCount) {
            *err = where + " has no index number";
            return false;
        }
        const int bank = mew ? 0x01 : index < 0x1F ? 0x09 : index < 0x4A ? 0x0A : index < 0x74 ? 0x0B : index < 0x99 ? 0x0C : 0x0D;
        const uint8_t* data = nullptr;
        size_t size = 0;
        std::vector<uint8_t> shades;
        if (tiles < 5 || tiles > kBoxTiles || !bank_data(rom, bank, stats[11] | stats[12] << 8, &data, &size) ||
            !decode_gen1_picture(data, size, tiles, &shades)) {
            *err = where + " is damaged";
            return false;
        }
        // The palette id is a byte, so this stays inside bank 1C.
        const uint8_t* colours = &rom[r.palettes.offset() + rom[r.palette_ids.offset() + n] * 8];
        Palette palette;
        for (int c = 0; c < 4; c++) palette[c] = rgb555(colours + c * 2, r.sgb);
        out->push_back(place(shades, tiles, palette));
    }
    return true;
}

bool decode_gen2(const Gen2Rom& r, const std::vector<uint8_t>& rom, std::vector<Picture>* out, std::string* err) {
    for (int n = 1; n <= kGen2Size; n++) {
        const std::string where = "picture " + std::to_string(n);
        const int tiles = rom[r.stats.offset() + (n - 1) * kGen2StatsLength + 17] & 0x0F;
        // Unown has one entry per letter in a table of its own; the first is A.
        const uint8_t* pointer = n == kUnown ? &rom[r.unown_pointers.offset()] : &rom[r.pointers.offset() + (n - 1) * 6];
        int bank = pointer[0];
        if (r.crystal) bank += 0x36;
        else if (bank == 0x13) bank = 0x1F;
        else if (bank == 0x14) bank = 0x20;
        else if (bank == 0x1F) bank = 0x2E;
        const uint8_t* data = nullptr;
        size_t size = 0;
        std::vector<uint8_t> unpacked;
        if (tiles < 5 || tiles > kBoxTiles || !bank_data(rom, bank, pointer[1] | pointer[2] << 8, &data, &size) ||
            !decompress_lz3(data, size, kMaxUnpacked, &unpacked) || unpacked.size() < (size_t)tiles * tiles * 16) {
            *err = where + " is damaged";
            return false;
        }
        // 2bpp tiles, column by column. What follows them belongs to the animation.
        const int w = tiles * 8;
        std::vector<uint8_t> shades((size_t)w * w);
        for (int y = 0; y < w; y++)
            for (int x = 0; x < w; x++) {
                const uint8_t* row = &unpacked[(size_t)(x / 8 * w + y) * 2];
                const int bit = 7 - x % 8;
                shades[(size_t)y * w + x] = (uint8_t)(((row[0] >> bit) & 1) | ((row[1] >> bit) & 1) << 1);
            }
        const uint8_t* colours = &rom[r.palettes.offset() + n * 8];
        out->push_back(place(shades, tiles, {Rgb{255, 255, 255}, rgb555(colours, false), rgb555(colours + 2, false), Rgb{0, 0, 0}}));
    }
    return true;
}

bool known_version(const std::vector<uint8_t>& rom, size_t size, const uint8_t (&sum)[2], std::string* err) {
    if (rom.size() != size) *err = "the ROM has the wrong size (" + std::to_string(rom.size()) + " bytes)";
    else if (rom[0x14E] != sum[0] || rom[0x14F] != sum[1]) *err = "the ROM has another checksum";
    else return true;
    return false;
}

} // namespace

bool decode_gen1_picture(const uint8_t* data, size_t size, int tiles, std::vector<uint8_t>* shades) {
    if (tiles < 1 || tiles > kBoxTiles || size < 1 || data[0] != (tiles << 4 | tiles)) return false;
    BitReader in(data + 1, size - 1);
    std::vector<uint8_t> plane[2]; // low and high bit of each shade
    const int first = in.bit(), second = 1 - first;
    if (!read_plane(in, tiles, &plane[first])) return false;
    const int mode = in.bit() ? 1 + in.bit() : 0;
    if (!read_plane(in, tiles, &plane[second])) return false;

    undo_delta(&plane[first], tiles);
    if (mode != 1) undo_delta(&plane[second], tiles);
    if (mode != 0)
        for (size_t i = 0; i < plane[0].size(); i++) plane[second][i] ^= plane[first][i];

    const int w = tiles * 8;
    shades->assign((size_t)w * w, 0);
    for (int y = 0; y < w; y++)
        for (int x = 0; x < w; x++) {
            const size_t at = (size_t)(x / 8) * w + y;
            const int bit = 7 - x % 8;
            (*shades)[(size_t)y * w + x] = (uint8_t)(((plane[0][at] >> bit) & 1) | ((plane[1][at] >> bit) & 1) << 1);
        }
    return true;
}

bool decompress_lz3(const uint8_t* data, size_t size, size_t max_out, std::vector<uint8_t>* out) {
    enum { Literal, Iterate, Alternate, Zero, Repeat, Flip, Reverse, Long };
    out->clear();
    size_t at = 0;
    auto left = [&](size_t n) { return size - at >= n; };
    while (left(1)) {
        const uint8_t head = data[at++];
        if (head == 0xFF) return true;
        int command = head >> 5;
        size_t length = (head & 0x1F) + 1;
        if (command == Long) { // three more command bits and a 10-bit length
            if (!left(1)) return false;
            command = (head >> 2) & 7;
            length = ((size_t)(head & 3) << 8 | data[at++]) + 1;
        }
        if (length > max_out - out->size()) return false;
        switch (command) {
        case Literal:
            if (!left(length)) return false;
            out->insert(out->end(), data + at, data + at + length);
            at += length;
            break;
        case Iterate:
            if (!left(1)) return false;
            out->insert(out->end(), length, data[at++]);
            break;
        case Alternate:
            if (!left(2)) return false;
            for (size_t i = 0; i < length; i++) out->push_back(data[at + i % 2]);
            at += 2;
            break;
        case Zero: out->insert(out->end(), length, 0); break;
        case Repeat:
        case Flip:
        case Reverse: {
            // One byte: back from here. Two bytes, big-endian: from the start of the output.
            if (!left(1)) return false;
            size_t from = 0;
            if (data[at] & 0x80) {
                const size_t back = (size_t)(data[at++] & 0x7F) + 1;
                if (back > out->size()) return false;
                from = out->size() - back;
            } else {
                if (!left(2)) return false;
                from = (size_t)data[at] << 8 | data[at + 1];
                at += 2;
                if (from >= out->size()) return false;
            }
            if (command == Reverse && length > from + 1) return false;
            for (size_t i = 0; i < length; i++) {
                uint8_t b = (*out)[command == Reverse ? from - i : from + i];
                if (command == Flip) {
                    uint8_t mirrored = 0;
                    for (int bit = 0; bit < 8; bit++) mirrored = (uint8_t)(mirrored << 1 | ((b >> bit) & 1));
                    b = mirrored;
                }
                out->push_back(b);
            }
            break;
        }
        default: return false;
        }
    }
    return false; // no end mark
}

bool decode_pictures(const std::string& game_id, const std::vector<uint8_t>& rom, std::vector<Picture>* out,
                     std::string* err) {
    std::string reason = "no pictures are known for this game";
    out->clear();
    bool ok = false;
    for (const Gen1Rom& r : kGen1Roms)
        if (game_id == r.id) ok = known_version(rom, kGen1RomSize, r.sum, &reason) && decode_gen1(r, rom, out, &reason);
    for (const Gen2Rom& r : kGen2Roms)
        if (game_id == r.id) ok = known_version(rom, kGen2RomSize, r.sum, &reason) && decode_gen2(r, rom, out, &reason);
    if (ok) return true;
    out->clear();
    if (err) *err = reason;
    return false;
}

std::vector<InstalledGame> picture_sources(const std::vector<InstalledGame>& installed) {
    std::vector<InstalledGame> out;
    for (const char* id : {"pokecrystal", "pokegold", "pokesilver", "pokeyellow", "pokered", "pokeblue"})
        for (const InstalledGame& g : installed)
            if (g.game.id == id) out.push_back(g);
    return out;
}

PictureSet load_pictures(const std::vector<InstalledGame>& installed) {
    PictureSet set;
    for (const InstalledGame& g : picture_sources(installed)) {
        // From the ROMs folder (unpacked in memory), else from a build's own copy.
        bool read = false;
        std::string err = "the ROM could not be read";
        std::vector<uint8_t> rom;
        if (!g.source.file.empty()) read = read_rom(g.source, &rom, &err);
        else rom = platform::read_bytes(g.rom, &read);
        if (read && decode_pictures(g.game.id, rom, &set.pictures, &err)) {
            set.game_id = g.game.id;
            break;
        }
        set.problems.push_back(g.game.id + ": " + err);
    }
    return set;
}

} // namespace pv::app::dex
