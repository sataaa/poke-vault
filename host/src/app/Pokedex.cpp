#include "Pokedex.hpp"

#include <algorithm>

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

Owners collect_owners(const SaveLibrary& library, const std::function<SaveSummary(const std::string&)>& summary) {
    Owners owners{};
    for (const char* id : kGameIds)
        for (const SaveRecord& r : library.saves_for_game(id)) {
            const SaveSummary s = summary(r.id);
            if (s.valid) add_owned(&owners, r.game_id, s.info.owned);
        }
    return owners;
}

int owned_count(const Owners& owners, int size) {
    return (int)std::count_if(owners.begin(), owners.begin() + size, [](uint8_t m) { return m != 0; });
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
