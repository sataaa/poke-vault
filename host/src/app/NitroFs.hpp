// The DS cartridge formats the Pokédex reads its pictures from: the ROM's file system (its name
// and allocation tables), NARC archives, LZ11 data, NCGR tiles and NCLR palettes. Pure functions
// over bytes, checked at every read: damaged data gives false, never a wild access.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pv::app::nitro {

// Where a file lies in the ROM.
struct Span {
    uint64_t at = 0, size = 0;
};

// The file at `path` ("a/0/0/4") in a ROM's file name table (`fnt`) and file allocation table
// (`fat`). False, with the reason, when it is not there or the tables are damaged.
bool find_file(const std::vector<uint8_t>& fnt, const std::vector<uint8_t>& fat, const std::string& path, Span* out,
               std::string* err);

// Takes one file out of a ROM as it streams by, from its start, in pieces: the header first, then the
// two tables (they come before the files), then the file. Only those are kept.
class FileReader {
public:
    // At most `max_file` bytes for the file.
    FileReader(std::string path, uint64_t max_file) : m_path(std::move(path)), m_max(max_file) {}
    // The next `n` bytes of the ROM. False once it needs no more: the file is whole, or the ROM is
    // damaged (`error()` says why).
    bool feed(const uint8_t* data, size_t n);
    bool whole() const { return m_step == Step::Done; }
    const std::string& error() const { return m_err; }
    const std::vector<uint8_t>& header() const { return m_header.bytes; }
    const std::vector<uint8_t>& file() const { return m_file.bytes; }
    // What the ROM had passed when it stopped (its read cost).
    uint64_t read() const { return m_pos; }

private:
    struct Part {
        uint64_t at = 0, size = 0;
        std::vector<uint8_t> bytes;
        bool take(uint64_t pos, const uint8_t* data, size_t n); // true once whole
    };
    enum class Step { Header, Tables, File, Done, Failed };
    bool fail(const std::string& why);
    std::string m_path;
    uint64_t m_max, m_pos = 0;
    Step m_step = Step::Header;
    Part m_header, m_fnt, m_fat, m_file;
    std::string m_err;
};

// The files of a NARC archive, as places in `narc`. False when it is no NARC or a file lies outside it.
bool narc_files(const std::vector<uint8_t>& narc, std::vector<Span>* out);

// LZ11 data (a 0x11 header with the unpacked size, then flagged blocks of literal bytes and back
// references of three kinds). False if it is cut off, refers to bytes that do not exist yet or
// unpacks to more than `max_out`.
bool decompress_lz11(const uint8_t* data, size_t size, size_t max_out, std::vector<uint8_t>* out);

// The 4-bit pixels of an NCGR file: `width` x `height` tiles of 8x8, kept as tiles (each 32 bytes,
// row by row) or as one picture scanned row by row; the left pixel of a byte in its low half.
struct Tiles {
    int width = 0, height = 0; // in tiles
    bool scanned = false;
    std::vector<uint8_t> data;
    // The colour index at pixel x, y; 0 outside.
    int at(int x, int y) const;
};
bool read_ncgr(const uint8_t* data, size_t size, Tiles* out);

// The first 16 colours of an NCLR file (BGR555), as RGB.
using Rgb = std::array<uint8_t, 3>;
bool read_nclr(const uint8_t* data, size_t size, std::array<Rgb, 16>* out);

// Undoes the scrambling of a Gen 4 Pokémon picture's pixels: each 16-bit word XORed with the next
// value of the games' random number generator, seeded from the last word going backwards (Diamond
// and Pearl) or from the first going forwards (Platinum, HeartGold, SoulSilver).
void unscramble(std::vector<uint8_t>* data, bool from_end);

} // namespace pv::app::nitro
