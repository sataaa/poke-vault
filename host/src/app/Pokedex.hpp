// The Pokédex across every save in the library: which species exist, and which
// games have a save that owns them.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "Catalogue.hpp"
#include "Gen1Save.hpp"
#include "SaveLibrary.hpp"

namespace pv::app::dex {

constexpr int kGen1Size = 151, kGen2Size = 251;

// The games that can own a species. A game's place here is its bit in Owners.
constexpr std::array<const char*, 6> kGameIds = {"pokered",  "pokeblue",   "pokeyellow",
                                                 "pokegold", "pokesilver", "pokecrystal"};
constexpr int kFirstGen2Slot = 3;
int game_slot(const std::string& game_id); // -1 for any other game

// English name (UTF-8) of species 1..251; empty for any other number.
const char* species_name(int number);

// 251 when Gold, Silver or Crystal is installed, otherwise 151.
int dex_size(const std::vector<InstalledGame>& installed);

// Per species (index = number - 1): one bit per game with a save that owns it.
using Owners = std::array<uint8_t, kGen2Size>;
void add_owned(Owners* owners, const std::string& game_id, const gen1::OwnedSet& owned);
// Every save in the library except deleted ones, whether or not its game is
// installed. Saves that are blank, missing or damaged add nothing.
Owners collect_owners(const SaveLibrary& library, const std::function<SaveSummary(const std::string&)>& summary);

int owned_count(const Owners& owners, int size);

enum class Filter { All, Owned, Missing };
// The species numbers to list, in order.
std::vector<int> list_species(const Owners& owners, int size, Filter filter);

} // namespace pv::app::dex
