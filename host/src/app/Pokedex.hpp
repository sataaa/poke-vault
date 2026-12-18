// The Pokédex across every save in the library: which species exist, and which
// games have a save that owns them. Running games add what their memory says
// (the live view); the committed saves stay the base and are never changed by it.
//
// It is always the National Pokédex. Its games are the catalogue's games whose save holds a
// Pokédex (the roster); it runs to the last species of the newest generation among the installed
// ones. Spin-offs never add to it.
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

constexpr int kGen1Size = 151, kGen2Size = 251, kGen3Size = 386, kGen4Size = 493, kGen5Size = 649;
constexpr int kNationalSize = (int)gen1::kNationalSpecies; // the widest Pokédex a save is read for
static_assert(kNationalSize == kGen5Size, "the owned flags cover the newest generation");

// A generation of the main games: its species (in National order), its region, and the save layouts
// (games.json "save") of its games. A newer generation is a new row here, not new code.
struct Generation {
    int number = 0;
    int first = 0, last = 0;
    const char* region = ""; // for host.log; the UI names it through the string table
    std::array<const char*, 3> layouts{};
};
const std::vector<Generation>& generations();
// The generation of a save layout, of a catalogue game (by its layout), or of a species; null for none.
const Generation* generation_of_layout(const std::string& layout);
const Generation* generation_of_game(const std::string& game_id); // through the process's game definitions
const Generation* generation_at(int number);

// English name (UTF-8) of a species in the National Pokédex; empty for any other number.
const char* species_name(int number);

// The games that can own a species: the catalogue's games whose save holds a Pokédex, in catalogue
// order. Their ids key everything below; a game's place in it is only an index.
std::vector<std::string> roster(const std::vector<CatalogGame>& catalog);

// The last species of the newest generation among the installed games that hold a Pokédex
// (151, 251, 386, 493, 649); 151 when there is none.
int dex_size(const std::vector<InstalledGame>& installed);

// What the saves own, one set per game of the roster.
class Owners {
public:
    Owners() = default;
    explicit Owners(std::vector<std::string> roster);
    const std::vector<std::string>& roster() const { return m_roster; }
    int place(const std::string& game_id) const; // -1 for a game not in the roster
    // Adds a game's flags; nothing for a game not in the roster.
    void add(const std::string& game_id, const gen1::OwnedSet& owned);
    void add_at(int place, const gen1::OwnedSet& owned);
    const gen1::OwnedSet& of(int place) const { return m_sets[place]; }
    gen1::OwnedSet& at(int place) { return m_sets[place]; }
    bool owned(int number) const;     // some game owns species `number`
    int games_owning(int number) const;
    bool operator==(const Owners&) const = default;

private:
    std::vector<std::string> m_roster;
    std::vector<gen1::OwnedSet> m_sets;
};

// What one committed save owns, by save id.
struct SavedDex {
    std::string game_id;
    gen1::OwnedSet owned;
    bool operator==(const SavedDex&) const = default;
};
using SavedById = std::map<std::string, SavedDex>;

// Every save in the library except deleted ones, whether or not its game is installed. Saves that
// are blank, missing or damaged add nothing. `by_save` (optional) gets what each of those saves owns.
Owners collect_owners(const std::vector<std::string>& roster, const SaveLibrary& library,
                      const std::function<SaveSummary(const std::string&)>& summary, SavedById* by_save = nullptr);

int owned_count(const Owners& owners, int size);

// Live view. A running Game Boy game keeps its player data in work RAM in the same layout as in its
// save: the trainer name, ID and owned flags are read there in one request. (A Game Boy Advance
// game has none: it shows what it saved.)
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
// The committed owners plus every live game. `unsaved` (optional) gets, per game, the species its
// live flags own while the committed save that game plays (`saved`) does not yet. Another save of
// the same game owning it changes nothing.
Owners merge_live(const Owners& committed, const std::vector<LiveGame>& live, const SavedById& saved, Owners* unsaved);

// Each unsaved catch pops once. `announced` holds, per game, the species whose catch has popped;
// a species leaves it when that catch is no longer unsaved (saved, or the game ended). While the
// overlay is closed nothing pops. Returns the species (numbers) to pop now.
std::vector<int> catches_to_pop(const Owners& unsaved, bool open, Owners* announced);

enum class Filter { All, Owned, Missing };
// The species numbers to list, in order.
std::vector<int> list_species(const Owners& owners, int size, Filter filter);

// The generations a list of `size` species shows, each with the place in `list` of its first
// species (the jump chips). A generation with nothing listed has place -1.
struct Section {
    const Generation* generation = nullptr;
    int place = -1;
};
std::vector<Section> sections(const std::vector<int>& list, int size);
// The section the list shows at `place` (the first listed place of a row in view): the last section
// whose first place is at or before it; 0 when there is none.
int section_at(const std::vector<Section>& sections, int place);
// The section LB/RB (or Tab) reaches from `current`, skipping those with nothing listed; `current`
// when there is none that way.
int step_section(const std::vector<Section>& sections, int current, int step);
// What LB/RB do in the Pokédex. With two generations or more: the next one that way with something
// listed (`section`), nothing at an end. With one: the next filter that way (`filter`), nothing at an
// end, as before there were generations. -1 for nothing.
struct GenerationKey {
    int section = -1, filter = -1;
};
GenerationKey generation_key(const std::vector<Section>& sections, int lit, Filter filter, int step);
// The chip keyboard focus reaches from `current` going `step` (from -1 the first, from the count the
// last), skipping generations with nothing listed; -1 when there is none that way.
int chip_step(const std::vector<Section>& sections, int current, int step);

// The saves that own a species (the species card), committed saves first by id, then a running
// game's catch not saved yet (marked unsaved, once per save).
struct SaveOwning {
    std::string save_id, game_id;
    bool unsaved = false;
    bool operator==(const SaveOwning&) const = default;
};
std::vector<SaveOwning> saves_owning(int number, const SavedById& saved, const std::vector<LiveGame>& live);

// Columns of the species grid for a view `width` wide: as many tiles of at least `min_tile` (with
// `gap` between them) as fit, within `fewest`..`most`.
int grid_columns(double width, double min_tile, double gap, int fewest, int most);

// The Pokédex's data: what the committed saves own, what the running games add, and what pops.
// The app gives it read-only snapshots (the catalogue's roster, the library and its revision, the
// running sessions) and asks it which live reads to make; nothing here draws or reads a file
// itself, so all of it can be tested without a game.
class Tracker {
public:
    void set_roster(std::vector<std::string> roster); // the catalogue changed: everything is read again
    void invalidate() { m_stale = true; }             // the installed games changed (the size follows them)

    // Live reads, per running session (by instance id): the last read taken, and what it said.
    uint64_t read_taken(const std::string& instance) const;
    // Takes a read answered with `sequence`; returns what host.log says about the game now when that
    // changed ("" otherwise).
    std::string take_read(const std::string& instance, const std::string& game_id, uint64_t sequence,
                          const std::vector<uint8_t>& bytes);
    const std::optional<gen1::OwnedSet>& live_of(const std::string& instance) const;
    void forget(const std::string& instance) { m_reads.erase(instance); } // a session that starts again

    struct Running {
        std::string instance, game_id, save_id;
        bool finished = false;
    };
    // Reads the committed saves again when the library's revision changed (taken before reading: a
    // save committed meanwhile is read next time), then merges the running games' live flags.
    // Returns true when what the Pokédex shows changed. `unsaved_said` (optional) gets the host.log
    // line when the unsaved catches changed: "Pokedex unsaved catches: [25]; owned 87; unsaved in [pokered]".
    bool refresh(const SaveLibrary& library, const std::function<SaveSummary(const std::string&)>& summary, int size,
                 const std::vector<Running>& running, std::string* unsaved_said = nullptr);
    // The species whose unsaved catch pops now (each once; nothing while closed).
    std::vector<int> pops(bool open) { return catches_to_pop(m_unsaved, open, &m_announced); }

    void set_filter(Filter f);
    Filter filter() const { return m_filter; }

    int size() const { return m_size; }
    int owned() const { return m_owned; }
    const Owners& owners() const { return m_owners; }
    const Owners& unsaved() const { return m_unsaved; }
    const SavedById& saved() const { return m_saved; }
    const std::vector<LiveGame>& live() const { return m_live; }
    const std::vector<int>& list() const { return m_list; }

private:
    struct LiveRead {
        uint64_t sequence = 0;
        std::optional<gen1::OwnedSet> owned;
        std::string said;
    };
    std::vector<std::string> m_roster;
    std::map<std::string, LiveRead> m_reads;
    uint64_t m_rev = 0;
    bool m_stale = true;
    int m_size = kGen1Size, m_owned = 0;
    Filter m_filter = Filter::All;
    Owners m_committed, m_owners, m_unsaved, m_announced;
    SavedById m_saved;
    std::vector<LiveGame> m_live;
    std::vector<int> m_list;
};

} // namespace pv::app::dex
