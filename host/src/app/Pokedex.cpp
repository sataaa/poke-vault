#include "Pokedex.hpp"

#include <algorithm>

#include "Gen2Save.hpp"

namespace pv::app::dex {

namespace {

// UTF-8, in number order.
constexpr const char* kNames[] = {
    "Bulbasaur", "Ivysaur", "Venusaur", "Charmander", "Charmeleon", "Charizard", "Squirtle", "Wartortle",
    "Blastoise", "Caterpie", "Metapod", "Butterfree", "Weedle", "Kakuna", "Beedrill", "Pidgey", "Pidgeotto",
    "Pidgeot", "Rattata", "Raticate", "Spearow", "Fearow", "Ekans", "Arbok", "Pikachu", "Raichu", "Sandshrew",
    "Sandslash", "Nidoran\xE2\x99\x80", "Nidorina", "Nidoqueen", "Nidoran\xE2\x99\x82", "Nidorino", "Nidoking",
    "Clefairy", "Clefable", "Vulpix", "Ninetales", "Jigglypuff", "Wigglytuff", "Zubat", "Golbat", "Oddish", "Gloom",
    "Vileplume", "Paras", "Parasect", "Venonat", "Venomoth", "Diglett", "Dugtrio", "Meowth", "Persian", "Psyduck",
    "Golduck", "Mankey", "Primeape", "Growlithe", "Arcanine", "Poliwag", "Poliwhirl", "Poliwrath", "Abra",
    "Kadabra", "Alakazam", "Machop", "Machoke", "Machamp", "Bellsprout", "Weepinbell", "Victreebel", "Tentacool",
    "Tentacruel", "Geodude", "Graveler", "Golem", "Ponyta", "Rapidash", "Slowpoke", "Slowbro", "Magnemite",
    "Magneton", "Farfetch'd", "Doduo", "Dodrio", "Seel", "Dewgong", "Grimer", "Muk", "Shellder", "Cloyster",
    "Gastly", "Haunter", "Gengar", "Onix", "Drowzee", "Hypno", "Krabby", "Kingler", "Voltorb", "Electrode",
    "Exeggcute", "Exeggutor", "Cubone", "Marowak", "Hitmonlee", "Hitmonchan", "Lickitung", "Koffing", "Weezing",
    "Rhyhorn", "Rhydon", "Chansey", "Tangela", "Kangaskhan", "Horsea", "Seadra", "Goldeen", "Seaking", "Staryu",
    "Starmie", "Mr. Mime", "Scyther", "Jynx", "Electabuzz", "Magmar", "Pinsir", "Tauros", "Magikarp", "Gyarados",
    "Lapras", "Ditto", "Eevee", "Vaporeon", "Jolteon", "Flareon", "Porygon", "Omanyte", "Omastar", "Kabuto",
    "Kabutops", "Aerodactyl", "Snorlax", "Articuno", "Zapdos", "Moltres", "Dratini", "Dragonair", "Dragonite",
    "Mewtwo", "Mew", "Chikorita", "Bayleef", "Meganium", "Cyndaquil", "Quilava", "Typhlosion", "Totodile",
    "Croconaw", "Feraligatr", "Sentret", "Furret", "Hoothoot", "Noctowl", "Ledyba", "Ledian", "Spinarak", "Ariados",
    "Crobat", "Chinchou", "Lanturn", "Pichu", "Cleffa", "Igglybuff", "Togepi", "Togetic", "Natu", "Xatu", "Mareep",
    "Flaaffy", "Ampharos", "Bellossom", "Marill", "Azumarill", "Sudowoodo", "Politoed", "Hoppip", "Skiploom",
    "Jumpluff", "Aipom", "Sunkern", "Sunflora", "Yanma", "Wooper", "Quagsire", "Espeon", "Umbreon", "Murkrow",
    "Slowking", "Misdreavus", "Unown", "Wobbuffet", "Girafarig", "Pineco", "Forretress", "Dunsparce", "Gligar",
    "Steelix", "Snubbull", "Granbull", "Qwilfish", "Scizor", "Shuckle", "Heracross", "Sneasel", "Teddiursa",
    "Ursaring", "Slugma", "Magcargo", "Swinub", "Piloswine", "Corsola", "Remoraid", "Octillery", "Delibird",
    "Mantine", "Skarmory", "Houndour", "Houndoom", "Kingdra", "Phanpy", "Donphan", "Porygon2", "Stantler",
    "Smeargle", "Tyrogue", "Hitmontop", "Smoochum", "Elekid", "Magby", "Miltank", "Blissey", "Raikou", "Entei",
    "Suicune", "Larvitar", "Pupitar", "Tyranitar", "Lugia", "Ho-Oh", "Celebi",
};
static_assert(std::size(kNames) == kGen2Size, "one name per species");

// Work RAM of the running games (pret symbols). Red and Blue keep the player name at
// wPlayerName and the save's main data from wMainDataStart, which begins with the owned
// flags; Yellow has both one byte lower. Gold, Silver and Crystal keep the save's player
// data from wPlayerData on.
constexpr uint32_t kGen1NameRam = 0xD158, kGen1MainRam = 0xD2F7; // save: gen1::kPlayerName, gen1::kOwned
constexpr uint32_t kGoldSilverPlayerData = 0xD1A1, kCrystalPlayerData = 0xD47B; // save: gen2::kPlayerData
constexpr uint32_t kGen2OwnedBytes = (kGen2Size + 7) / 8;

struct LiveLayout {
    MemorySpan span;
    uint32_t id = 0, name = 0, owned = 0; // offsets into the span
    int species = 0;
};

LiveLayout live_layout(const std::string& game_id) {
    const int slot = game_slot(game_id);
    if (slot < 0) return {};
    if (slot < kFirstGen2Slot) {
        const uint32_t lower = game_id == "pokeyellow" ? 1 : 0;
        // The main data, from the owned flags to the trainer ID, follows the save's order.
        const uint32_t owned = kGen1MainRam - kGen1NameRam;
        const uint32_t id = owned + (uint32_t)(gen1::kPlayerId - gen1::kOwned);
        return {{kGen1NameRam - lower, id + 2}, id, 0, owned, kGen1Size};
    }
    const gen2::Layout layout = game_id == "pokecrystal" ? gen2::Layout::Crystal : gen2::Layout::GoldSilver;
    const uint32_t base = layout == gen2::Layout::Crystal ? kCrystalPlayerData : kGoldSilverPlayerData;
    const uint32_t owned = (uint32_t)(gen2::caught_offset(layout) - gen2::kPlayerData);
    return {{base, owned + kGen2OwnedBytes}, 0, (uint32_t)(gen2::kPlayerName - gen2::kPlayerData), owned, kGen2Size};
}

// A name the player could have given: letters and spaces, ended by the terminator. Work RAM
// is cleared when the game starts, so before a save is loaded or a name chosen this fails
// (but Red, Blue and Yellow copy a placeholder name there for their title screen).
bool is_name(const uint8_t* p) {
    if (p[0] < 0x80) return false;
    for (size_t i = 1; i < gen1::kPlayerNameLength; i++) {
        if (p[i] == 0x50) return true;
        if (p[i] < 0x7F) return false;
    }
    return false;
}

} // namespace

const char* species_name(int number) { return number >= 1 && number <= kGen2Size ? kNames[number - 1] : ""; }

int game_slot(const std::string& game_id) {
    const auto it = std::find(kGameIds.begin(), kGameIds.end(), game_id);
    return it == kGameIds.end() ? -1 : (int)(it - kGameIds.begin());
}

int dex_size(const std::vector<InstalledGame>& installed) {
    for (const InstalledGame& g : installed)
        if (game_slot(g.game.id) >= kFirstGen2Slot) return kGen2Size;
    return kGen1Size;
}

void add_owned(Owners* owners, const std::string& game_id, const gen1::OwnedSet& owned) {
    const int slot = game_slot(game_id);
    if (slot < 0) return;
    for (size_t i = 0; i < owners->size(); i++)
        if (owned[i]) (*owners)[i] |= (uint8_t)(1 << slot);
}

Owners collect_owners(const SaveLibrary& library, const std::function<SaveSummary(const std::string&)>& summary,
                      std::map<std::string, gen1::OwnedSet>* by_save) {
    Owners owners{};
    if (by_save) by_save->clear();
    for (const char* id : kGameIds)
        for (const SaveRecord& r : library.saves_for_game(id)) {
            const SaveSummary s = summary(r.id);
            if (!s.valid) continue;
            add_owned(&owners, r.game_id, s.info.owned);
            if (by_save) (*by_save)[r.id] = s.info.owned;
        }
    return owners;
}

int owned_count(const Owners& owners, int size) {
    return (int)std::count_if(owners.begin(), owners.begin() + size, [](uint8_t m) { return m != 0; });
}

MemorySpan live_span(const std::string& game_id) { return live_layout(game_id).span; }

std::optional<gen1::OwnedSet> live_owned(const std::string& game_id, const std::vector<uint8_t>& bytes) {
    const LiveLayout l = live_layout(game_id);
    if (!l.span.length || bytes.size() != l.span.length || !is_name(&bytes[l.name])) return std::nullopt;
    // The trainer ID is set when a game starts or a save loads; cleared, it is 0. (One trainer in
    // 65,536 really has ID 0; that game shows only what it saved.)
    if (!bytes[l.id] && !bytes[l.id + 1]) return std::nullopt;
    const uint8_t* flags = &bytes[l.owned];
    const uint32_t count = (uint32_t)(l.species + 7) / 8;
    if (flags[count - 1] >> (l.species % 8)) return std::nullopt; // no species there
    return gen1::read_owned(flags, (size_t)l.species);
}

std::optional<gen1::OwnedSet> next_live(const std::optional<gen1::OwnedSet>& before, const std::string& game_id,
                                        const std::vector<uint8_t>& reply) {
    return reply.empty() ? before : live_owned(game_id, reply);
}

std::optional<gen1::OwnedSet> live_contribution(const std::optional<gen1::OwnedSet>& live, bool session_finished) {
    return session_finished ? std::nullopt : live;
}

Owners merge_live(const Owners& committed, const std::vector<LiveGame>& live,
                  const std::map<std::string, gen1::OwnedSet>& saved, Owners* unsaved) {
    Owners out = committed;
    if (unsaved) *unsaved = Owners{};
    for (const LiveGame& g : live) {
        const int slot = game_slot(g.game_id);
        if (slot < 0) continue;
        const uint8_t bit = (uint8_t)(1 << slot);
        const auto own = saved.find(g.save_id);
        for (size_t i = 0; i < out.size(); i++) {
            if (!g.owned[i]) continue;
            out[i] |= bit;
            if (unsaved && (own == saved.end() || !own->second[i])) (*unsaved)[i] |= bit;
        }
    }
    return out;
}

std::vector<int> catches_to_pop(const Owners& unsaved, bool open, Owners* announced) {
    std::vector<int> out;
    for (size_t i = 0; i < unsaved.size(); i++) {
        uint8_t& a = (*announced)[i];
        a &= unsaved[i]; // saved or ended: forgotten, so a later catch pops again
        if (!open) continue;
        if (unsaved[i] & ~a) out.push_back((int)i + 1);
        a |= unsaved[i];
    }
    return out;
}

std::vector<int> list_species(const Owners& owners, int size, Filter filter) {
    std::vector<int> out;
    for (int n = 1; n <= size; n++) {
        const bool owned = owners[n - 1] != 0;
        if (filter == Filter::All || owned == (filter == Filter::Owned)) out.push_back(n);
    }
    return out;
}

} // namespace pv::app::dex
