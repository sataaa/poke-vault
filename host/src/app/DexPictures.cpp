#include "DexPictures.hpp"

#include <algorithm>
#include <functional>

#include "../platform/Fs.hpp"
#include "NitroFs.hpp"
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

// The US and European ROMs the catalogue accepts, known by the game code and version in their header.
struct Gen3Rom {
    const char* id;
    char code[5];
    uint8_t version;
    Gen3Tables tables;
};
constexpr int kGen3Species = 411; // internal species 1..411 (past them come the egg and Unown's letters)
constexpr Gen3Rom kGen3Roms[] = {
    {"pokeemerald", "BPEE", 0, {0x31DC82, 0x301418, 0x303678, kGen3Species}},
    {"pokefirered", "BPRE", 1, {0x25205E, 0x23511C, 0x23737C, kGen3Species}},
    {"pokeleafgreen", "BPGE", 1, {0x25203A, 0x2350F8, 0x237358, kGen3Species}},
    {"pokeruby", "AXVE", 2, {0x1FC52E, 0x1E836C, 0x1EA5CC, kGen3Species}},
    {"pokesapphire", "AXPE", 2, {0x1FC4BE, 0x1E82FC, 0x1EA55C, kGen3Species}},
};
constexpr size_t kGen3RomSize = 0x1000000;
constexpr size_t kGen3CodeAt = 0xAC, kGen3VersionAt = 0xBC;
constexpr uint32_t kGbaRom = 0x08000000;
constexpr size_t kGen3PictureBytes = kGen3PictureSize * kGen3PictureSize / 2; // 4 bits a pixel
constexpr size_t kGen3PaletteBytes = 16 * 2;
// Castform keeps its four forms one under the other; nothing is larger.
constexpr size_t kGen3MaxUnpacked = 4 * kGen3PictureBytes;

// The DS games, known by the first three letters of the game code in their header (the fourth is
// the region), and the path of their Pokémon picture archive in the ROM's file system.
struct DsRom {
    const char* id;
    char code[4];
    const char* archive;
    DsArchive kind;
    int species;
};
constexpr DsRom kDsRoms[] = {
    {"pokeblack", "IRB", "a/0/0/4", DsArchive::Gen5, kGen5Size},
    {"pokewhite", "IRA", "a/0/0/4", DsArchive::Gen5, kGen5Size},
    {"pokeblack2", "IRE", "a/0/0/4", DsArchive::Gen5, kGen5Size},
    {"pokewhite2", "IRD", "a/0/0/4", DsArchive::Gen5, kGen5Size},
    {"pokeheartgold", "IPK", "a/0/0/4", DsArchive::Gen4, kGen4Size},
    {"pokesoulsilver", "IPG", "a/0/0/4", DsArchive::Gen4, kGen4Size},
    {"pokeplatinum", "CPU", "poketool/pokegra/pl_pokegra.narc", DsArchive::Gen4, kGen4Size},
    {"pokediamond", "ADA", "poketool/pokegra/pokegra.narc", DsArchive::Gen4FromEnd, kGen4Size},
    {"pokepearl", "APA", "poketool/pokegra/pokegra.narc", DsArchive::Gen4FromEnd, kGen4Size},
};
constexpr size_t kDsCodeAt = 0x0C;
constexpr uint64_t kMaxArchive = 32ull << 20; // the archives are about 8 to 12 MiB
constexpr int kGen4Files = 6, kGen4MaleFront = 3, kGen4FemaleFront = 2, kGen4Palette = 4;
constexpr int kGen5Files = 20, kGen5Front = 0, kGen5Palette = 18;
// A Gen 5 front picture is 96x96 drawn from four pieces whose tiles follow one another: 64x64 at
// the top left, 32x64 to its right, 64x32 under it and 32x32 in the corner (x, y, width, height).
constexpr int kGen5Pieces[4][4] = {{0, 0, 64, 64}, {64, 0, 32, 64}, {0, 64, 64, 32}, {64, 64, 32, 32}};
constexpr size_t kGen5MaxUnpacked = 0x4000;

const DsRom* ds_rom(const std::string& game_id) {
    for (const DsRom& r : kDsRoms)
        if (game_id == r.id) return &r;
    return nullptr;
}

using Rgb = std::array<uint8_t, 3>;
using Palette = std::array<Rgb, 4>;
using Palette16 = std::array<Rgb, 16>;

uint16_t u16le(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t u32le(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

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

// LZ77 data a ROM pointer leads to, unpacked: false unless the pointer is inside the ROM and the
// data is whole and at least `least` bytes long.
bool unpack_at(const std::vector<uint8_t>& rom, uint32_t pointer, size_t least, std::vector<uint8_t>* out) {
    if (pointer < kGbaRom || pointer - kGbaRom >= rom.size()) return false;
    const size_t at = pointer - kGbaRom;
    return decompress_lz77(rom.data() + at, rom.size() - at, kGen3MaxUnpacked, out) && out->size() >= least;
}

bool known_gen3(const std::vector<uint8_t>& rom, const Gen3Rom& r, std::string* err) {
    if (rom.size() != kGen3RomSize) *err = "the ROM has the wrong size (" + std::to_string(rom.size()) + " bytes)";
    else if (!std::equal(r.code, r.code + 4, rom.begin() + kGen3CodeAt) || rom[kGen3VersionAt] != r.version)
        *err = "the ROM is another version";
    else return true;
    return false;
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

bool decompress_lz77(const uint8_t* data, size_t size, size_t max_out, std::vector<uint8_t>* out) {
    out->clear();
    if (size < 4 || data[0] != 0x10) return false;
    const size_t want = (size_t)data[1] | (size_t)data[2] << 8 | (size_t)data[3] << 16;
    if (want > max_out) return false;
    out->reserve(want);
    size_t at = 4;
    while (out->size() < want) {
        if (at >= size) return false;
        const uint8_t flags = data[at++];
        for (int b = 7; b >= 0 && out->size() < want; b--) {
            if (!((flags >> b) & 1)) {
                if (at >= size) return false;
                out->push_back(data[at++]);
                continue;
            }
            // A back reference: 4 bits of length (3..18) and 12 bits of distance (1..4096).
            if (size - at < 2) return false;
            const size_t length = (size_t)(data[at] >> 4) + 3, back = ((size_t)(data[at] & 0x0F) << 8 | data[at + 1]) + 1;
            at += 2;
            if (back > out->size() || length > want - out->size()) return false;
            for (size_t i = 0; i < length; i++) out->push_back((*out)[out->size() - back]);
        }
    }
    return true;
}

bool decode_gen3_pictures(const std::vector<uint8_t>& rom, const Gen3Tables& t, std::vector<Picture>* out,
                          std::string* err) {
    out->clear();
    const size_t entries = (size_t)t.species + 1; // the picture tables start with species 0
    if (t.species < kGen3Size || (size_t)t.national + (size_t)t.species * 2 > rom.size() ||
        (size_t)t.pictures + entries * 8 > rom.size() || (size_t)t.palettes + entries * 8 > rom.size()) {
        *err = "the ROM has no species tables there";
        return false;
    }
    // Each National number from exactly one internal species; numbers past 386 are not in the Pokédex.
    std::vector<int> internal(kGen3Size + 1, 0);
    for (int i = 1; i <= t.species; i++) {
        const int n = u16le(&rom[t.national + (size_t)(i - 1) * 2]);
        if (n < 1 || n > kGen3Size) continue;
        if (internal[n]) {
            *err = "No." + std::to_string(n) + " comes from two species";
            return false;
        }
        internal[n] = i;
    }
    for (int n = 1; n <= kGen3Size; n++)
        if (!internal[n]) {
            *err = "picture " + std::to_string(n) + " has no species";
            return false;
        }
    std::vector<uint8_t> tiles, colours;
    for (int n = 1; n <= kGen3Size; n++) {
        const std::string where = "picture " + std::to_string(n);
        const size_t i = (size_t)internal[n];
        // A form beyond the first (Castform's weathers, Deoxys's other form) follows it: only the first is shown.
        if (!unpack_at(rom, u32le(&rom[t.pictures + i * 8]), kGen3PictureBytes, &tiles) ||
            !unpack_at(rom, u32le(&rom[t.palettes + i * 8]), kGen3PaletteBytes, &colours)) {
            *err = where + " is damaged";
            out->clear();
            return false;
        }
        Palette16 palette;
        for (int c = 0; c < 16; c++) palette[c] = rgb555(&colours[c * 2], false);
        Picture p;
        p.size = kGen3PictureSize;
        p.background = {255, 255, 255}; // colour 0 only marks what is not drawn
        p.rgba.resize((size_t)kGen3PictureSize * kGen3PictureSize * 4);
        // 4bpp tiles, row by row, eight tiles to a row; the left pixel of a byte in its low half.
        for (int y = 0; y < kGen3PictureSize; y++)
            for (int x = 0; x < kGen3PictureSize; x++) {
                const uint8_t pair = tiles[(size_t)(y / 8 * 8 + x / 8) * 32 + (y % 8) * 4 + (x % 8) / 2];
                const int c = x % 2 ? pair >> 4 : pair & 0x0F;
                uint8_t* px = &p.rgba[((size_t)y * kGen3PictureSize + x) * 4];
                const Rgb& rgb = c ? palette[c] : p.background;
                std::copy(rgb.begin(), rgb.end(), px);
                px[3] = c ? 255 : 0;
            }
        out->push_back(std::move(p));
    }
    return true;
}

namespace {

// A DS picture: colour 0 only marks what is not drawn.
Picture ds_picture(int size, const std::array<Rgb, 16>& palette, const std::function<int(int, int)>& index) {
    Picture p;
    p.size = size;
    p.background = {255, 255, 255};
    p.rgba.resize((size_t)size * size * 4);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            const int c = index(x, y);
            uint8_t* px = &p.rgba[((size_t)y * size + x) * 4];
            const Rgb& rgb = c ? palette[c] : p.background;
            std::copy(rgb.begin(), rgb.end(), px);
            px[3] = c ? 255 : 0;
        }
    return p;
}

// The colour index of a Gen 5 front picture at x, y (see kGen5Pieces).
int gen5_index(const nitro::Tiles& t, int x, int y) {
    int first = 0; // the piece's first tile
    for (const auto& piece : kGen5Pieces) {
        const int px = piece[0], py = piece[1], w = piece[2], h = piece[3];
        if (x >= px && x < px + w && y >= py && y < py + h) {
            const int dx = x - px, dy = y - py;
            const size_t i = (size_t)(first + dy / 8 * (w / 8) + dx / 8) * 32 + (dy % 8) * 4 + (dx % 8) / 2;
            return dx % 2 ? t.data[i] >> 4 : t.data[i] & 0x0F;
        }
        first += w / 8 * (h / 8);
    }
    return 0;
}

// The ROM is known by its header code alone here: the stream stops once the picture archive is whole,
// so the dump's own checksum is never reached. A changed ROM that still parses can only give other
// pictures; every read is bounded, so it cannot crash or read outside the ROM.
bool ds_from_reader(const DsRom& r, const nitro::FileReader& reader, std::vector<Picture>* out, std::string* err) {
    if (!reader.whole()) {
        *err = reader.error().empty() ? "the ROM ends before its picture archive" : reader.error();
        return false;
    }
    if (reader.header().size() < kDsCodeAt + 3 || !std::equal(r.code, r.code + 3, reader.header().begin() + kDsCodeAt)) {
        *err = "the ROM is another game";
        return false;
    }
    return decode_ds_pictures(reader.file(), r.kind, r.species, out, err);
}

} // namespace

bool decode_ds_pictures(const std::vector<uint8_t>& narc, DsArchive kind, int species, std::vector<Picture>* out,
                        std::string* err) {
    out->clear();
    std::vector<nitro::Span> files;
    if (!nitro::narc_files(narc, &files)) {
        *err = "the picture archive is damaged";
        return false;
    }
    const bool gen5 = kind == DsArchive::Gen5;
    const int per = gen5 ? kGen5Files : kGen4Files;
    if (species < 1 || files.size() < (size_t)(species + 1) * per) {
        *err = "the picture archive has " + std::to_string(files.size()) + " files";
        return false;
    }
    auto bytes = [&](int i) { return narc.data() + files[i].at; };
    std::vector<uint8_t> unpacked;
    for (int n = 1; n <= species; n++) {
        const std::string where = "picture " + std::to_string(n);
        const int base = n * per;
        std::array<Rgb, 16> palette;
        nitro::Tiles tiles;
        bool ok = nitro::read_nclr(bytes(base + (gen5 ? kGen5Palette : kGen4Palette)),
                                   (size_t)files[base + (gen5 ? kGen5Palette : kGen4Palette)].size, &palette);
        if (gen5) {
            const nitro::Span& f = files[base + kGen5Front];
            ok = ok && nitro::decompress_lz11(bytes(base + kGen5Front), (size_t)f.size, kGen5MaxUnpacked, &unpacked) &&
                 nitro::read_ncgr(unpacked.data(), unpacked.size(), &tiles) && tiles.width * tiles.height == 144 &&
                 !tiles.scanned;
        } else {
            // Species with only a female form have no male picture.
            const int front = base + (files[base + kGen4MaleFront].size ? kGen4MaleFront : kGen4FemaleFront);
            ok = ok && nitro::read_ncgr(bytes(front), (size_t)files[front].size, &tiles) && tiles.width * 8 >= kGen4PictureSize &&
                 tiles.height * 8 >= kGen4PictureSize;
            if (ok) nitro::unscramble(&tiles.data, kind == DsArchive::Gen4FromEnd);
        }
        if (!ok) {
            *err = where + " is damaged";
            out->clear();
            return false;
        }
        // Gen 4 keeps two frames side by side: the first is the picture.
        if (gen5) out->push_back(ds_picture(kGen5PictureSize, palette, [&](int x, int y) { return gen5_index(tiles, x, y); }));
        else out->push_back(ds_picture(kGen4PictureSize, palette, [&](int x, int y) { return tiles.at(x, y); }));
    }
    return true;
}

bool decode_ds_rom(const std::string& game_id, const std::vector<uint8_t>& rom, std::vector<Picture>* out, std::string* err) {
    out->clear();
    const DsRom* r = ds_rom(game_id);
    if (!r) {
        *err = "no pictures are known for this game";
        return false;
    }
    nitro::FileReader reader(r->archive, kMaxArchive);
    constexpr size_t kPiece = 0x8000;
    for (size_t at = 0; at < rom.size() && reader.feed(rom.data() + at, std::min(kPiece, rom.size() - at)); at += kPiece) {
    }
    return ds_from_reader(*r, reader, out, err);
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
    for (const Gen3Rom& r : kGen3Roms)
        if (game_id == r.id) ok = known_gen3(rom, r, &reason) && decode_gen3_pictures(rom, r.tables, out, &reason);
    if (ok) return true;
    out->clear();
    if (err) *err = reason;
    return false;
}

std::vector<InstalledGame> picture_sources(const std::vector<InstalledGame>& installed) {
    std::vector<InstalledGame> out;
    for (const char* id : {"pokeblack2", "pokewhite2", "pokeblack", "pokewhite", "pokeheartgold", "pokesoulsilver",
                           "pokeplatinum", "pokediamond", "pokepearl", "pokeemerald", "pokefirered", "pokeleafgreen", "pokeruby", "pokesapphire", "pokecrystal", "pokegold",
                           "pokesilver", "pokeyellow", "pokered", "pokeblue"})
        for (const InstalledGame& g : installed)
            if (g.game.id == id) out.push_back(g);
    return out;
}

PictureSet load_pictures(const std::vector<InstalledGame>& installed, const std::atomic<bool>* cancel) {
    PictureSet set;
    auto cancelled = [&] { return cancel && cancel->load(); };
    for (const InstalledGame& g : picture_sources(installed)) {
        if (cancelled()) return {};
        // From the ROMs folder, unpacked in memory.
        std::string err = "the ROM could not be read";
        set.tried.push_back(source_key(g));
        if (const DsRom* r = ds_rom(g.game.id)) {
            // Only the archive is kept, as the ROM streams by: a DS ROM is up to 512 MiB.
            nitro::FileReader reader(r->archive, kMaxArchive);
            const bool read =
                stream_rom(g.source, [&](const uint8_t* data, size_t n) { return !cancelled() && reader.feed(data, n); }, &err);
            if (cancelled()) return {};
            set.rom_read = reader.read();
            if (read && ds_from_reader(*r, reader, &set.pictures, &err)) {
                set.game_id = g.game.id;
                break;
            }
            set.problems.push_back(g.game.id + ": " + err);
            continue;
        }
        std::vector<uint8_t> rom;
        const bool read = read_rom(g.source, &rom, &err);
        if (read && decode_pictures(g.game.id, rom, &set.pictures, &err)) {
            set.game_id = g.game.id;
            break;
        }
        set.problems.push_back(g.game.id + ": " + err);
    }
    return set;
}

std::string source_key(const InstalledGame& game) {
    return game.game.id + "|" + game.source.file.generic_string() + "|" + game.source.inner + "|" + game.source.sha1;
}

bool pictures_stale(const std::vector<InstalledGame>& installed, const PictureSet& last) {
    const std::vector<InstalledGame> sources = picture_sources(installed);
    if (last.tried.size() > sources.size()) return true;
    for (size_t i = 0; i < last.tried.size(); i++)
        if (source_key(sources[i]) != last.tried[i]) return true;
    return last.game_id.empty() && sources.size() > last.tried.size();
}

} // namespace pv::app::dex
