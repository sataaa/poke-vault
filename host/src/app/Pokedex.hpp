// The Pokédex across every save in the library: which species exist, and which
// games have a save that owns them. Running games add what their memory says
// (the live view); the committed saves stay the base and are never changed by it.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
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
// `by_save` (optional) gets what each of those saves owns, by save id.
Owners collect_owners(const SaveLibrary& library, const std::function<SaveSummary(const std::string&)>& summary,
                      std::map<std::string, gen1::OwnedSet>* by_save = nullptr);

int owned_count(const Owners& owners, int size);

// Live view. A running game keeps its player data in work RAM in the same layout as in its
// save: the trainer name, ID and owned flags are read there in one request.
struct MemorySpan {
    uint32_t address = 0, length = 0; // length 0: the game has no live view
};
MemorySpan live_span(const std::string& game_id);
// The owned flags in `bytes` (read from live_span), or nothing when the game is in no state to
// tell: its player name is not a name or its trainer ID is 0 (power on, title screen, no save
// loaded), or a flag beyond the last species is set.
std::optional<gen1::OwnedSet> live_owned(const std::string& game_id, const std::vector<uint8_t>& bytes);

// A running game's live flags after a read: a reply that is empty (the game did not answer)
// keeps what it said before; a reply in no readable state drops them.
std::optional<gen1::OwnedSet> next_live(const std::optional<gen1::OwnedSet>& before, const std::string& game_id,
                                        const std::vector<uint8_t>& reply);
// What a game adds to the Pokédex: its live flags while its session runs, nothing once it has
// finished (its save is committed by then, or it crashed).
std::optional<gen1::OwnedSet> live_contribution(const std::optional<gen1::OwnedSet>& live, bool session_finished);

struct LiveGame {
    std::string game_id;
    std::string save_id; // the save the running game plays
    gen1::OwnedSet owned;
    bool operator==(const LiveGame&) const = default;
};
// The committed owners plus every live game. `unsaved` (optional) gets, per species, the bit of
// each game whose live flags own it while the committed save that game plays (`saved`, by save
// id) does not yet. Another save of the same game owning it changes nothing.
Owners merge_live(const Owners& committed, const std::vector<LiveGame>& live,
                  const std::map<std::string, gen1::OwnedSet>& saved, Owners* unsaved);

// Each unsaved catch pops once. `announced` holds, per species, the games whose catch has
// popped; a bit leaves it when that catch is no longer unsaved (saved, or the game ended). While
// the overlay is closed nothing pops. Returns the species (numbers) to pop now.
std::vector<int> catches_to_pop(const Owners& unsaved, bool open, Owners* announced);

enum class Filter { All, Owned, Missing };
// The species numbers to list, in order.
std::vector<int> list_species(const Owners& owners, int size, Filter filter);

} // namespace pv::app::dex
