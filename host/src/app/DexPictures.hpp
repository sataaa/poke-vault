// Decodes the front picture of every species from a Game Boy, Game Boy Advance or DS ROM in the
// player's ROMs folder. Pure functions over bytes, checked at every read: a damaged
// ROM gives false, never a wild access. Nothing decoded is written to disk.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "Catalogue.hpp"

namespace pv::app::dex {

constexpr int kPictureSize = 56;     // 7x7 tiles, the box the Game Boy games draw a picture in
constexpr int kGen3PictureSize = 64; // 8x8 tiles on the Game Boy Advance
constexpr int kGen4PictureSize = 80; // Diamond to SoulSilver
constexpr int kGen5PictureSize = 96; // Black to White 2

struct Picture {
    int size = kPictureSize; // its width and height
    // `size` rows of RGBA. The background (colour 0) keeps its colour but has alpha 0.
    std::vector<uint8_t> rgba;
    std::array<uint8_t, 3> background{};
};

// Gen 1 picture data of `tiles` x `tiles` tiles -> shades 0..3, row by row.
bool decode_gen1_picture(const uint8_t* data, size_t size, int tiles, std::vector<uint8_t>* shades);

// Gen 2 LZ data up to its end mark. False if it is cut off, refers to bytes
// that do not exist yet or grows beyond `max_out`.
bool decompress_lz3(const uint8_t* data, size_t size, size_t max_out, std::vector<uint8_t>* out);

// Game Boy Advance LZ77 data (a 0x10 header with the unpacked size, then flagged blocks of
// literal bytes and back references). False if it is cut off, refers to bytes that do not exist
// yet or unpacks to more than `max_out`.
bool decompress_lz77(const uint8_t* data, size_t size, size_t max_out, std::vector<uint8_t>* out);

// Where a Gen 3 ROM keeps what its pictures need (offsets into the ROM): the table that gives each
// internal species number its National number (16-bit, from species 1), and the front picture and
// palette tables (8-byte entries indexed by internal number, each starting with a pointer to LZ77
// data). `species` is the number of internal species the first table covers.
struct Gen3Tables {
    uint32_t national = 0, pictures = 0, palettes = 0;
    int species = 0;
};
// The 386 pictures of a Gen 3 ROM with those tables, in National order. Every National number must
// come from exactly one internal species. False, with the reason in `err`, when anything is out of
// place.
bool decode_gen3_pictures(const std::vector<uint8_t>& rom, const Gen3Tables& tables, std::vector<Picture>* out,
                          std::string* err);

// How a DS game keeps its Pokémon pictures in its picture archive (a NARC): six files a species
// (Gen 4: back and front pictures, then the normal palette), the pixels scrambled from the last word
// (Diamond, Pearl) or the first (Platinum, HeartGold, SoulSilver); or twenty (Gen 5: the front
// picture first, LZ11-packed, its normal palette the 19th). Species 0 comes first.
enum class DsArchive { Gen4FromEnd, Gen4, Gen5 };
// The front pictures of species 1..`species` from such an archive, in National order. False, with the
// reason in `err`, when any of them is missing or damaged.
bool decode_ds_pictures(const std::vector<uint8_t>& narc, DsArchive kind, int species, std::vector<Picture>* out,
                        std::string* err);
// The same from a whole DS ROM of `game_id` (its file system leads to the archive). Used by the tests;
// the app reads the archive as the ROM streams by (load_pictures).
bool decode_ds_rom(const std::string& game_id, const std::vector<uint8_t>& rom, std::vector<Picture>* out, std::string* err);

// All pictures of one game, in number order: 151 from a Gen 1 ROM, 251 from a
// Gen 2 ROM, 386 from a Gen 3 ROM. False, with the reason in `err`, when the ROM is not the known
// version of `game_id` or any picture is invalid.
bool decode_pictures(const std::string& game_id, const std::vector<uint8_t>& rom, std::vector<Picture>* out,
                     std::string* err);

// The installed games that have pictures, the newest release first: Black 2, White 2, Black, White
// (every species up to 649), HeartGold, SoulSilver, Platinum, Diamond, Pearl (493), Emerald,
// FireRed, LeafGreen, Ruby, Sapphire (386), Crystal, Gold, Silver (251), Yellow, Red, Blue (151).
// The newest game also sets how long the Pokédex is (dex_size), so its pictures cover all of it.
// The whole Pokédex takes its pictures from one game, so they look alike.
std::vector<InstalledGame> picture_sources(const std::vector<InstalledGame>& installed);

struct PictureSet {
    std::string game_id; // the game they come from; empty when no game was usable
    std::vector<Picture> pictures;
    std::vector<std::string> problems; // one line per game that was passed over
    std::vector<std::string> tried;    // source_key of each game read, in order (the last one gave the pictures)
    uint64_t rom_read = 0;             // DS: how far into the ROM the read went (bytes unpacked)
};
// Reads the pictures of the first usable game. A DS ROM takes a second or two to stream through: the
// app reads them on a worker thread, and `cancel` (optional) ends the read early with no pictures.
PictureSet load_pictures(const std::vector<InstalledGame>& installed, const std::atomic<bool>* cancel = nullptr);

// What a picture source is read from: its game and its file (a game whose file changes is read again).
std::string source_key(const InstalledGame& game);
// Whether load_pictures would now read differently from the run that gave `last`: a game it read
// changed or left, one came in before them, or none gave pictures and there is a new one to try.
// A damaged best ROM is so not read again each time the shelf changes.
bool pictures_stale(const std::vector<InstalledGame>& installed, const PictureSet& last);

} // namespace pv::app::dex
