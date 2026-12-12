// Decodes the front picture of every species from a Game Boy ROM in the player's
// ROMs folder. Pure functions over bytes, checked at every read: a damaged
// ROM gives false, never a wild access. Nothing decoded is written to disk.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "Catalogue.hpp"

namespace pv::app::dex {

constexpr int kPictureSize = 56; // 7x7 tiles, the box the games draw a picture in

struct Picture {
    // kPictureSize rows of RGBA. The background (colour 0) keeps its colour but has alpha 0.
    std::vector<uint8_t> rgba;
    std::array<uint8_t, 3> background{};
};

// Gen 1 picture data of `tiles` x `tiles` tiles -> shades 0..3, row by row.
bool decode_gen1_picture(const uint8_t* data, size_t size, int tiles, std::vector<uint8_t>* shades);

// Gen 2 LZ data up to its end mark. False if it is cut off, refers to bytes
// that do not exist yet or grows beyond `max_out`.
bool decompress_lz3(const uint8_t* data, size_t size, size_t max_out, std::vector<uint8_t>* out);

// All pictures of one game, in number order: 151 from a Gen 1 ROM, 251 from a
// Gen 2 ROM. False, with the reason in `err`, when the ROM is not the known
// version of `game_id` or any picture is invalid.
bool decode_pictures(const std::string& game_id, const std::vector<uint8_t>& rom, std::vector<Picture>* out,
                     std::string* err);

// The installed games that have pictures, best first: Crystal, Gold, Silver, Yellow, Red, Blue.
std::vector<InstalledGame> picture_sources(const std::vector<InstalledGame>& installed);

struct PictureSet {
    std::string game_id; // the game they come from; empty when no game was usable
    std::vector<Picture> pictures;
    std::vector<std::string> problems; // one line per game that was passed over
};
// Reads the pictures of the first usable game.
PictureSet load_pictures(const std::vector<InstalledGame>& installed);

} // namespace pv::app::dex
