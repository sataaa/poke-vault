#include "Pokedex.hpp"

#include <algorithm>
#include <cmath>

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
    // Hoenn
    "Treecko", "Grovyle", "Sceptile", "Torchic", "Combusken", "Blaziken", "Mudkip", "Marshtomp", "Swampert",
    "Poochyena", "Mightyena", "Zigzagoon", "Linoone", "Wurmple", "Silcoon", "Beautifly", "Cascoon", "Dustox", "Lotad",
    "Lombre", "Ludicolo", "Seedot", "Nuzleaf", "Shiftry", "Taillow", "Swellow", "Wingull", "Pelipper", "Ralts", "Kirlia",
    "Gardevoir", "Surskit", "Masquerain", "Shroomish", "Breloom", "Slakoth", "Vigoroth", "Slaking", "Nincada", "Ninjask",
    "Shedinja", "Whismur", "Loudred", "Exploud", "Makuhita", "Hariyama", "Azurill", "Nosepass", "Skitty", "Delcatty",
    "Sableye", "Mawile", "Aron", "Lairon", "Aggron", "Meditite", "Medicham", "Electrike", "Manectric", "Plusle", "Minun",
    "Volbeat", "Illumise", "Roselia", "Gulpin", "Swalot", "Carvanha", "Sharpedo", "Wailmer", "Wailord", "Numel",
    "Camerupt", "Torkoal", "Spoink", "Grumpig", "Spinda", "Trapinch", "Vibrava", "Flygon", "Cacnea", "Cacturne",
    "Swablu", "Altaria", "Zangoose", "Seviper", "Lunatone", "Solrock", "Barboach", "Whiscash", "Corphish", "Crawdaunt",
    "Baltoy", "Claydol", "Lileep", "Cradily", "Anorith", "Armaldo", "Feebas", "Milotic", "Castform", "Kecleon",
    "Shuppet", "Banette", "Duskull", "Dusclops", "Tropius", "Chimecho", "Absol", "Wynaut", "Snorunt", "Glalie", "Spheal",
    "Sealeo", "Walrein", "Clamperl", "Huntail", "Gorebyss", "Relicanth", "Luvdisc", "Bagon", "Shelgon", "Salamence",
    "Beldum", "Metang", "Metagross", "Regirock", "Regice", "Registeel", "Latias", "Latios", "Kyogre", "Groudon",
    "Rayquaza", "Jirachi", "Deoxys",
    // Sinnoh
    "Turtwig", "Grotle", "Torterra", "Chimchar", "Monferno", "Infernape", "Piplup", "Prinplup", "Empoleon", "Starly",
    "Staravia", "Staraptor", "Bidoof", "Bibarel", "Kricketot", "Kricketune", "Shinx", "Luxio", "Luxray", "Budew",
    "Roserade", "Cranidos", "Rampardos", "Shieldon", "Bastiodon", "Burmy", "Wormadam", "Mothim", "Combee",
    "Vespiquen", "Pachirisu", "Buizel", "Floatzel", "Cherubi", "Cherrim", "Shellos", "Gastrodon", "Ambipom",
    "Drifloon", "Drifblim", "Buneary", "Lopunny", "Mismagius", "Honchkrow", "Glameow", "Purugly", "Chingling",
    "Stunky", "Skuntank", "Bronzor", "Bronzong", "Bonsly", "Mime Jr.", "Happiny", "Chatot", "Spiritomb", "Gible",
    "Gabite", "Garchomp", "Munchlax", "Riolu", "Lucario", "Hippopotas", "Hippowdon", "Skorupi", "Drapion", "Croagunk",
    "Toxicroak", "Carnivine", "Finneon", "Lumineon", "Mantyke", "Snover", "Abomasnow", "Weavile", "Magnezone",
    "Lickilicky", "Rhyperior", "Tangrowth", "Electivire", "Magmortar", "Togekiss", "Yanmega", "Leafeon", "Glaceon",
    "Gliscor", "Mamoswine", "Porygon-Z", "Gallade", "Probopass", "Dusknoir", "Froslass", "Rotom", "Uxie", "Mesprit",
    "Azelf", "Dialga", "Palkia", "Heatran", "Regigigas", "Giratina", "Cresselia", "Phione", "Manaphy", "Darkrai",
    "Shaymin", "Arceus",
    // Unova
    "Victini", "Snivy", "Servine", "Serperior", "Tepig", "Pignite", "Emboar", "Oshawott", "Dewott", "Samurott",
    "Patrat", "Watchog", "Lillipup", "Herdier", "Stoutland", "Purrloin", "Liepard", "Pansage", "Simisage", "Pansear",
    "Simisear", "Panpour", "Simipour", "Munna", "Musharna", "Pidove", "Tranquill", "Unfezant", "Blitzle", "Zebstrika",
    "Roggenrola", "Boldore", "Gigalith", "Woobat", "Swoobat", "Drilbur", "Excadrill", "Audino", "Timburr", "Gurdurr",
    "Conkeldurr", "Tympole", "Palpitoad", "Seismitoad", "Throh", "Sawk", "Sewaddle", "Swadloon", "Leavanny",
    "Venipede", "Whirlipede", "Scolipede", "Cottonee", "Whimsicott", "Petilil", "Lilligant", "Basculin", "Sandile",
    "Krokorok", "Krookodile", "Darumaka", "Darmanitan", "Maractus", "Dwebble", "Crustle", "Scraggy", "Scrafty",
    "Sigilyph", "Yamask", "Cofagrigus", "Tirtouga", "Carracosta", "Archen", "Archeops", "Trubbish", "Garbodor",
    "Zorua", "Zoroark", "Minccino", "Cinccino", "Gothita", "Gothorita", "Gothitelle", "Solosis", "Duosion",
    "Reuniclus", "Ducklett", "Swanna", "Vanillite", "Vanillish", "Vanilluxe", "Deerling", "Sawsbuck", "Emolga",
    "Karrablast", "Escavalier", "Foongus", "Amoonguss", "Frillish", "Jellicent", "Alomomola", "Joltik", "Galvantula",
    "Ferroseed", "Ferrothorn", "Klink", "Klang", "Klinklang", "Tynamo", "Eelektrik", "Eelektross", "Elgyem",
    "Beheeyem", "Litwick", "Lampent", "Chandelure", "Axew", "Fraxure", "Haxorus", "Cubchoo", "Beartic", "Cryogonal",
    "Shelmet", "Accelgor", "Stunfisk", "Mienfoo", "Mienshao", "Druddigon", "Golett", "Golurk", "Pawniard", "Bisharp",
    "Bouffalant", "Rufflet", "Braviary", "Vullaby", "Mandibuzz", "Heatmor", "Durant", "Deino", "Zweilous",
    "Hydreigon", "Larvesta", "Volcarona", "Cobalion", "Terrakion", "Virizion", "Tornadus", "Thundurus", "Reshiram",
    "Zekrom", "Landorus", "Kyurem", "Keldeo", "Meloetta", "Genesect",
};
static_assert(std::size(kNames) == kNationalSize, "one name per species");

const std::vector<Generation> kGenerations = {
    {1, 1, kGen1Size, "Kanto", {"gen1"}},
    {2, kGen1Size + 1, kGen2Size, "Johto", {"goldsilver", "crystal"}},
    {3, kGen2Size + 1, kGen3Size, "Hoenn", {"rubysapphire", "emerald", "fireredleafgreen"}},
    {4, kGen3Size + 1, kGen4Size, "Sinnoh", {"diamondpearl", "platinum", "heartgoldsoulsilver"}},
    {5, kGen4Size + 1, kGen5Size, "Unova", {"blackwhite", "black2white2"}},
};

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
    const std::string layout = layout_of_game(game_id);
    if (layout == "gen1") {
        const uint32_t lower = game_id == "pokeyellow" ? 1 : 0;
        // The main data, from the owned flags to the trainer ID, follows the save's order.
        const uint32_t owned = kGen1MainRam - kGen1NameRam;
        const uint32_t id = owned + (uint32_t)(gen1::kPlayerId - gen1::kOwned);
        return {{kGen1NameRam - lower, id + 2}, id, 0, owned, kGen1Size};
    }
    if (layout != "goldsilver" && layout != "crystal") return {};
    const gen2::Layout l = layout == "crystal" ? gen2::Layout::Crystal : gen2::Layout::GoldSilver;
    const uint32_t base = l == gen2::Layout::Crystal ? kCrystalPlayerData : kGoldSilverPlayerData;
    const uint32_t owned = (uint32_t)(gen2::caught_offset(l) - gen2::kPlayerData);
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

const std::vector<Generation>& generations() { return kGenerations; }

const Generation* generation_of_layout(const std::string& layout) {
    for (const Generation& g : kGenerations)
        for (const char* l : g.layouts)
            if (l && layout == l) return &g;
    return nullptr;
}

const Generation* generation_of_game(const std::string& game_id) { return generation_of_layout(layout_of_game(game_id)); }

const Generation* generation_at(int number) {
    for (const Generation& g : kGenerations)
        if (number >= g.first && number <= g.last) return &g;
    return nullptr;
}

const char* species_name(int number) { return number >= 1 && number <= kNationalSize ? kNames[number - 1] : ""; }

std::vector<std::string> roster(const std::vector<CatalogGame>& catalog) {
    std::vector<std::string> out;
    for (const CatalogGame& g : catalog)
        if (generation_of_layout(g.save_layout) && std::find(out.begin(), out.end(), g.id) == out.end()) out.push_back(g.id);
    return out;
}

int dex_size(const std::vector<InstalledGame>& installed) {
    int size = kGen1Size;
    for (const InstalledGame& g : installed)
        if (const Generation* gen = generation_of_game(g.game.id)) size = std::max(size, gen->last);
    return size;
}

// --- Owners

Owners::Owners(std::vector<std::string> roster) : m_roster(std::move(roster)), m_sets(m_roster.size()) {}

int Owners::place(const std::string& game_id) const {
    const auto it = std::find(m_roster.begin(), m_roster.end(), game_id);
    return it == m_roster.end() ? -1 : (int)(it - m_roster.begin());
}

void Owners::add(const std::string& game_id, const gen1::OwnedSet& owned) {
    if (const int p = place(game_id); p >= 0) m_sets[p] |= owned;
}

void Owners::add_at(int place, const gen1::OwnedSet& owned) {
    if (place >= 0 && place < (int)m_sets.size()) m_sets[place] |= owned;
}

bool Owners::owned(int number) const {
    if (number < 1 || number > kNationalSize) return false;
    for (const auto& s : m_sets)
        if (s[number - 1]) return true;
    return false;
}

int Owners::games_owning(int number) const {
    if (number < 1 || number > kNationalSize) return 0;
    int n = 0;
    for (const auto& s : m_sets) n += s[number - 1] ? 1 : 0;
    return n;
}

Owners collect_owners(const std::vector<std::string>& roster, const SaveLibrary& library,
                      const std::function<SaveSummary(const std::string&)>& summary, SavedById* by_save) {
    Owners owners(roster);
    if (by_save) by_save->clear();
    for (const std::string& id : roster)
        for (const SaveRecord& r : library.saves_for_game(id)) {
            const SaveSummary s = summary(r.id);
            if (!s.valid && !s.ds_dex) continue;
            owners.add(r.game_id, s.info.owned);
            if (by_save) (*by_save)[r.id] = {r.game_id, s.info.owned};
        }
    return owners;
}

int owned_count(const Owners& owners, int size) {
    int n = 0;
    for (int i = 1; i <= std::min(size, kNationalSize); i++) n += owners.owned(i) ? 1 : 0;
    return n;
}

// --- live view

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

Owners merge_live(const Owners& committed, const std::vector<LiveGame>& live, const SavedById& saved, Owners* unsaved) {
    Owners out = committed;
    if (unsaved) *unsaved = Owners(committed.roster());
    for (const LiveGame& g : live) {
        const int p = out.place(g.game_id);
        if (p < 0) continue;
        out.add_at(p, g.owned);
        if (!unsaved) continue;
        const auto own = saved.find(g.save_id);
        unsaved->add_at(p, own == saved.end() ? g.owned : g.owned & ~own->second.owned);
    }
    return out;
}

std::vector<int> catches_to_pop(const Owners& unsaved, bool open, Owners* announced) {
    if (announced->roster() != unsaved.roster()) *announced = Owners(unsaved.roster());
    std::vector<bool> pop(kNationalSize, false);
    bool any = false;
    for (int p = 0; p < (int)unsaved.roster().size(); p++) {
        gen1::OwnedSet& a = announced->at(p);
        a &= unsaved.of(p); // saved or ended: forgotten, so a later catch pops again
        if (!open) continue;
        const gen1::OwnedSet fresh = unsaved.of(p) & ~a;
        if (fresh.any()) {
            any = true;
            for (int i = 0; i < kNationalSize; i++)
                if (fresh[i]) pop[i] = true;
        }
        a |= unsaved.of(p);
    }
    std::vector<int> out;
    if (any)
        for (int i = 0; i < kNationalSize; i++)
            if (pop[i]) out.push_back(i + 1);
    return out;
}

std::vector<int> list_species(const Owners& owners, int size, Filter filter) {
    std::vector<int> out;
    for (int n = 1; n <= std::min(size, kNationalSize); n++) {
        const bool owned = owners.owned(n);
        if (filter == Filter::All || owned == (filter == Filter::Owned)) out.push_back(n);
    }
    return out;
}

std::vector<Section> sections(const std::vector<int>& list, int size) {
    std::vector<Section> out;
    for (const Generation& g : kGenerations) {
        if (g.first > size) break;
        Section s{&g, -1};
        const auto it = std::lower_bound(list.begin(), list.end(), g.first);
        if (it != list.end() && *it <= g.last) s.place = (int)(it - list.begin());
        out.push_back(s);
    }
    return out;
}

int section_at(const std::vector<Section>& sections, int place) {
    int at = 0;
    for (int i = 0; i < (int)sections.size(); i++)
        if (sections[i].place >= 0 && sections[i].place <= place) at = i;
    return at;
}

int step_section(const std::vector<Section>& sections, int current, int step) {
    for (int i = current + step; step && i >= 0 && i < (int)sections.size(); i += step)
        if (sections[i].place >= 0) return i;
    return current;
}

GenerationKey generation_key(const std::vector<Section>& sections, int lit, Filter filter, int step) {
    GenerationKey key;
    if (step == 0) return key;
    if (sections.size() > 1) {
        const int to = step_section(sections, lit, step);
        if (to != lit) key.section = to;
    } else {
        const int to = (int)filter + (step > 0 ? 1 : -1);
        if (to >= (int)Filter::All && to <= (int)Filter::Missing) key.filter = to;
    }
    return key;
}

int chip_step(const std::vector<Section>& sections, int current, int step) {
    for (int i = current + step; step && i >= 0 && i < (int)sections.size(); i += step)
        if (sections[i].place >= 0) return i;
    return -1;
}

std::vector<SaveOwning> saves_owning(int number, const SavedById& saved, const std::vector<LiveGame>& live) {
    std::vector<SaveOwning> out;
    if (number < 1 || number > kNationalSize) return out;
    for (const auto& [id, s] : saved)
        if (s.owned[number - 1]) out.push_back({id, s.game_id, false});
    for (const LiveGame& g : live) {
        if (!g.owned[number - 1]) continue;
        const bool listed = std::any_of(out.begin(), out.end(), [&](const SaveOwning& o) { return o.save_id == g.save_id; });
        if (!listed) out.push_back({g.save_id, g.game_id, true});
    }
    return out;
}

int grid_columns(double width, double min_tile, double gap, int fewest, int most) {
    if (!(width > 0) || !std::isfinite(width)) return fewest; // also NaN
    const int fit = min_tile + gap > 0 ? (int)((width + gap) / (min_tile + gap)) : most;
    return std::clamp(fit, fewest, most);
}

// --- Tracker

void Tracker::set_roster(std::vector<std::string> roster) {
    if (roster == m_roster) return;
    m_roster = std::move(roster);
    m_announced = m_unsaved = Owners(m_roster);
    m_stale = true;
}

uint64_t Tracker::read_taken(const std::string& instance) const {
    const auto it = m_reads.find(instance);
    return it == m_reads.end() ? 0 : it->second.sequence;
}

std::string Tracker::take_read(const std::string& instance, const std::string& game_id, uint64_t sequence,
                               const std::vector<uint8_t>& bytes) {
    LiveRead& r = m_reads[instance];
    r.sequence = sequence;
    r.owned = next_live(r.owned, game_id, bytes);
    std::string said = bytes.empty() ? "did not answer"
                       : !r.owned    ? "not readable (name or trainer ID not set)"
                                     : "readable, owns " + std::to_string(r.owned->count());
    if (said == r.said) return {};
    r.said = said;
    return said;
}

const std::optional<gen1::OwnedSet>& Tracker::live_of(const std::string& instance) const {
    static const std::optional<gen1::OwnedSet> none;
    const auto it = m_reads.find(instance);
    return it == m_reads.end() ? none : it->second.owned;
}

bool Tracker::refresh(const SaveLibrary& library, const std::function<SaveSummary(const std::string&)>& summary, int size,
                      const std::vector<Running>& running, std::string* unsaved_said) {
    // A game adds what it said until its session ends; by then its save is committed (or it crashed).
    std::vector<LiveGame> live;
    for (const Running& r : running)
        if (const auto flags = live_contribution(live_of(r.instance), r.finished)) live.push_back({r.game_id, r.save_id, *flags});
    // Sessions that are gone keep nothing.
    for (auto it = m_reads.begin(); it != m_reads.end();)
        it = std::any_of(running.begin(), running.end(), [&](const Running& r) { return r.instance == it->first; })
                 ? std::next(it)
                 : m_reads.erase(it);
    const uint64_t rev = library.revision();
    const bool reread = m_stale || rev != m_rev || size != m_size;
    if (!reread && live == m_live) return false;
    if (reread) {
        m_stale = false;
        m_rev = rev;
        m_size = size;
        m_committed = collect_owners(m_roster, library, summary, &m_saved);
    }
    m_live = std::move(live);
    Owners unsaved;
    m_owners = merge_live(m_committed, m_live, m_saved, &unsaved);
    if (unsaved_said && unsaved != m_unsaved) {
        std::string list, games;
        for (int n = 1; n <= kNationalSize; n++)
            if (unsaved.owned(n)) list += (list.empty() ? "" : ",") + std::to_string(n);
        for (int p = 0; p < (int)unsaved.roster().size(); p++)
            if (unsaved.of(p).any()) games += (games.empty() ? "" : ",") + unsaved.roster()[p];
        *unsaved_said = "Pokedex unsaved catches: [" + list + "]; owned " + std::to_string(owned_count(m_owners, m_size)) +
                        "; unsaved in [" + games + "]";
    }
    m_unsaved = std::move(unsaved);
    m_owned = owned_count(m_owners, m_size);
    m_list = list_species(m_owners, m_size, m_filter);
    return true;
}

void Tracker::set_filter(Filter f) {
    if (m_filter == f) return;
    m_filter = f;
    m_list = list_species(m_owners, m_size, f);
}

} // namespace pv::app::dex
