// What only the Pokémon games of this collection need: which may run as a Super Game Boy, what a
// link can do to their catch-'em-all achievements, and Pokémon Box's National Pokédex warning.
// The launch plan (LaunchPlan) asks these; nothing else names a game for them.
//
// No Windows and no Siv3D code, so the rules can be tested without a game.
#pragma once

#include <string>
#include <vector>

namespace pv::app {

// Red and Blue only: the games that may run on mGBA as on a Super Game Boy (their own colours for
// each scene, and their border). Yellow, Gold, Silver and Crystal never do, even with the
// catalogue's flag.
bool super_game_boy_game(const std::string& game_id);

// The catch-'em-all achievements a link can harm, told to a signed-in player before linking.
//   - Blue, Silver and LeafGreen: a Pokémon traded in can stop the achievement from ever unlocking
//     on the save (on the Game Boy cable as well as on the Game Boy Advance link).
//   - FireRed, Ruby and Emerald: the achievement unlocks only on the step to its target during
//     play with achievements on; a link has them off, so near the target (the save owns at least
//     the target minus kCatchMargin) Pokémon received while linked do not count and can stop it.
//   - Every other game: nothing to tell.
enum class CatchWarning { None, TradeBlocks, NotCounted };
inline constexpr int kCatchMargin = 5;
// The species count the game's achievement waits for (0: none such for this game).
int catch_em_all_target(const std::string& game_id);
bool trade_blocks_catch_em_all(const std::string& game_id);
// Blue: its whole set pauses while the save owns a Pokémon Blue has no way to give (Mew, the Pokémon
// only in Red, the four that evolve by trade), and an owned Pokémon stays owned.
bool trade_locks_achievements(const std::string& game_id);
// The species whose own "catch it" achievement asks for the save's first: traded in before the player
// has caught it, that achievement can never unlock on the save (National Pokédex numbers).
std::vector<int> first_catch_species(const std::string& game_id);
// `owned`: the save's owned Pokédex count (-1 unknown or unreadable: warned, to be safe).
// `signed_in`: an account with achievements on.
CatchWarning catch_em_all_warning(const std::string& game_id, int owned, bool signed_in);

// Pokémon Box reads the Pokédex number of a Pokémon deposited from Ruby or Sapphire as its National
// number unless that save has the National Pokédex (`national`: gen3::national_dex, 1 when it has
// it, 0 when not, -1 unreadable), so its species achievements count the wrong Pokémon. A signed-in
// player is told before such a save goes into Box's Game Boy Advance.
bool box_national_dex_warning(const std::string& gc_game, const std::string& gba_game, int national, bool signed_in);

} // namespace pv::app
