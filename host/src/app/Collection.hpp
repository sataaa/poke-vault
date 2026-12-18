// The game collection the app is built around: its stable id, its games file, the screens and notes
// only its games have, the answers about single titles only it can give, and its default theme. The
// app is built with one collection, Pokémon, set in make_pokemon (Collection.cpp): everything that
// belongs to these games and not to the host is switched on there. Nothing chooses another one at
// run time; the switches are seams in the code, and the tests turn them off to check what they guard.
//
// No Windows and no Siv3D code, so the rules can be tested without a window.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "PokemonRules.hpp"

namespace pv::app::collection {

// What a collection may have. Without one, all of it is gone: no menu item, no focus stop, no test
// shortcut and no work in the background.
//  - Pokedex: the dock on the page and the Pokédex over it, the dock's stop on the top bar, the
//    pokedex test tokens, the pictures read from a ROM on a worker, the owned species read from
//    the saves and from the running games' memory.
//  - CatchNotes: the catch-'em-all note before a cable or a link.
//  - BoxNotes: the National Pokédex note before a Game Boy Advance game goes into a GameCube game.
//  - SecondCopy: "Play a second copy" of a running game whose cable links it with itself.
enum class Feature : uint32_t { Pokedex, CatchNotes, BoxNotes, SecondCopy };
constexpr uint32_t bit(Feature f) { return 1u << (uint32_t)f; }

// The questions about single titles. A rule that is not given answers no (nothing to tell).
struct TitleRules {
    bool (*super_game_boy)(const std::string& game_id) = nullptr;
    CatchWarning (*catch_warning)(const std::string& game_id, int owned, bool signed_in) = nullptr;
    int (*catch_target)(const std::string& game_id) = nullptr;
    bool (*box_warning)(const std::string& gc_game, const std::string& gba_game, int national, bool signed_in) = nullptr;
};

struct Collection {
    std::string id;                  // stable, never changed once shipped
    std::string catalogue;           // its games file, beside the app
    std::string default_theme;       // the theme folder shown when none is chosen (or the chosen one is gone)
    uint32_t features = 0;
    TitleRules rules;
    bool has(Feature f) const { return (features & bit(f)) != 0; }
};

// The collection the app is built with (Pokémon).
const Collection& builtin();

// The collection the rules ask: the built-in one. Only the tests set another, and put it back.
void use(const Collection& c);
const Collection& current();

// The current collection's title rules, its notes switched off by its features.
bool super_game_boy_title(const std::string& game_id);
CatchWarning catch_warning(const std::string& game_id, int owned, bool signed_in);
int catch_target(const std::string& game_id);
bool box_warning(const std::string& gc_game, const std::string& gba_game, int national, bool signed_in);

// --- what the Pokédex turns on
struct DexParts {
    bool dock = false;       // the dock on the page: drawn, its tooltip, its click; the stage keeps it clear
    bool tab_stop = false;   // the top bar's stop for it
    bool shortcuts = false;  // the pokedex test tokens of --then-open
    bool pictures = false;   // the picture atlas read from a ROM on a worker
    bool save_reads = false; // the owned species read from the saves
    bool live_reads = false; // the running games' memory read while it is open
    bool operator==(const DexParts&) const = default;
};
DexParts dex_parts(const Collection& c);
// Whether a --then-open token may act in this collection (the pokedex tokens need the Pokédex).
bool token_allowed(const Collection& c, const std::string& token);

} // namespace pv::app::collection
