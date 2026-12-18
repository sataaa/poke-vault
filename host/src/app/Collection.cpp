#include "Collection.hpp"

namespace pv::app::collection {

namespace {

Collection make_pokemon() {
    Collection c;
    c.id = "pokemon";
    c.catalogue = "games.json";
    c.default_theme = "pokeball";
    c.features = bit(Feature::Pokedex) | bit(Feature::CatchNotes) | bit(Feature::BoxNotes) | bit(Feature::SecondCopy);
    c.rules.super_game_boy = &app::super_game_boy_game;
    c.rules.catch_warning = &app::catch_em_all_warning;
    c.rules.catch_target = &app::catch_em_all_target;
    c.rules.box_warning = &app::box_national_dex_warning;
    return c;
}

const Collection*& in_use() {
    static const Collection* c = nullptr;
    return c;
}

} // namespace

const Collection& builtin() {
    static const Collection c = make_pokemon();
    return c;
}

void use(const Collection& c) { in_use() = &c; }

const Collection& current() { return in_use() ? *in_use() : builtin(); }

bool super_game_boy_title(const std::string& game_id) {
    const TitleRules& r = current().rules;
    return r.super_game_boy && r.super_game_boy(game_id);
}

CatchWarning catch_warning(const std::string& game_id, int owned, bool signed_in) {
    const Collection& c = current();
    if (!c.has(Feature::CatchNotes) || !c.rules.catch_warning) return CatchWarning::None;
    return c.rules.catch_warning(game_id, owned, signed_in);
}

int catch_target(const std::string& game_id) {
    const Collection& c = current();
    return c.has(Feature::CatchNotes) && c.rules.catch_target ? c.rules.catch_target(game_id) : 0;
}

bool box_warning(const std::string& gc_game, const std::string& gba_game, int national, bool signed_in) {
    const Collection& c = current();
    return c.has(Feature::BoxNotes) && c.rules.box_warning && c.rules.box_warning(gc_game, gba_game, national, signed_in);
}

DexParts dex_parts(const Collection& c) {
    const bool on = c.has(Feature::Pokedex);
    return DexParts{on, on, on, on, on, on};
}

bool token_allowed(const Collection& c, const std::string& token) {
    if (token.rfind("pokedex", 0) == 0) return c.has(Feature::Pokedex);
    return true;
}

} // namespace pv::app::collection
