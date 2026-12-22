#include "PokemonRules.hpp"

namespace pv::app {

bool super_game_boy_game(const std::string& id) { return id == "pokered" || id == "pokeblue"; }

int catch_em_all_target(const std::string& id) {
    if (id == "pokefirered") return 170;
    if (id == "pokeruby") return 177;
    if (id == "pokeemerald") return 212;
    return 0;
}

bool trade_blocks_catch_em_all(const std::string& id) { return id == "pokeblue" || id == "pokesilver" || id == "pokeleafgreen"; }

bool trade_locks_achievements(const std::string& id) { return id == "pokeblue"; }

std::vector<int> first_catch_species(const std::string& id) {
    if (id == "pokeyellow") return {1, 4, 7, 143, 150};
    if (id == "pokegold") return {143, 249, 250};
    if (id == "pokesilver") return {175, 249, 250};
    if (id == "pokecrystal") return {131, 143, 185, 243, 244, 245, 249, 250};
    return {};
}

CatchWarning catch_em_all_warning(const std::string& id, int owned, bool signed_in) {
    if (!signed_in) return CatchWarning::None;
    if (trade_blocks_catch_em_all(id)) return CatchWarning::TradeBlocks;
    const int target = catch_em_all_target(id);
    if (target > 0 && (owned < 0 || owned >= target - kCatchMargin)) return CatchWarning::NotCounted;
    return CatchWarning::None;
}

bool box_national_dex_warning(const std::string& gc_game, const std::string& gba_game, int national, bool signed_in) {
    return signed_in && gc_game == "pokeboxrs" && (gba_game == "pokeruby" || gba_game == "pokesapphire") && national != 1;
}

} // namespace pv::app
