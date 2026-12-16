// The link cable between two Game Boy Advance games. mGBA has no cable; the official gpSP core
// links two RetroArch instances through RetroArch's netplay: one game hosts on a port of this PC,
// the other connects to 127.0.0.1, and gpSP passes the cable's bytes between them (its "mul_poke"
// mode, the Pokémon games' own cable). The host's game leads the link: it is the one that
// confirms in the Cable Club.
//
// gpSP is not a core RetroAchievements accepts, so a linked game always plays with achievements
// off. Both games restart for the link (on gpSP) and again when it ends (on mGBA); the save file
// is the same 128 KiB flash on both cores, so it moves across unchanged.
//
// No Windows and no Siv3D code, so the rules can be tested without a game.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pv::app {

// The core a linked Game Boy Advance game plays on.
inline constexpr const char* kLinkCore = "gpsp";
// The only address a linked game ever connects to.
inline constexpr const char* kNetplayAddress = "127.0.0.1";

// Ruby, Sapphire, Emerald, FireRed and LeafGreen: linked with each other only, never with a Game
// Boy game.
bool gen3_link_game(const std::string& game_id);
// Whether the core is the link core.
bool is_link_core(const std::string& core);

// A game's part in the link: the host listens, the client connects to it.
enum class NetplayRole { None, Host, Client };
// RetroArch's arguments for that part (empty for None or without a port). The client connects to
// 127.0.0.1 only.
std::vector<std::string> netplay_arguments(NetplayRole role, uint16_t port);

// What RetroArch's log says about the link, read as it grows.
enum class NetplayState {
    Waiting,   // started, nothing said yet
    Listening, // the host: its netplay server is up (its socket listens), no partner yet
    Joined,    // both games are linked
    Left,      // the other game went away (it turned off or ended)
    Failed,    // the host could not listen, or the client could not connect
};
// The state after `lines` (new log lines), starting from `current`. RetroArch 1.22.2:
//   host:   `You have joined as player 1` once its server socket is set up (netplay_new binds
//           before it); `Failed to set up netplay sockets.`, `Failed to listen on both IPv6 and
//           IPv4.` or `Failed to set a hosting address.` when it cannot; `<nick> has joined as
//           player 2`; `"<nick>" has disconnected`.
//   client: `Connected to: "host"`, `You have joined as player 2`; `Failed to ...` before that;
//           `Netplay disconnected` after.
NetplayState netplay_state_in_log(NetplayRole role, const std::string& lines, NetplayState current);
// A host whose partner may connect now (its server listens, or someone already joined).
bool host_listening(NetplayState s);

// The file RetroArch really keeps the game's save in: the last `[Override] Redirecting save file
// to "..."` of its log (empty when the log names none). A netplay client is first sent to
// saves\.netplay\, and moved back to the session's saves folder once gpSP sets up its packet
// interface (RetroArch 1.22.2); the commit reads whichever file the log names last.
std::string save_file_in_log(const std::string& log);

// The hardcore setting a session gets: the player's wish, never on the link core (no achievements
// there at all). A save that was played linked goes back to hardcore on mGBA like any other save
// (the library still records that it was linked; nothing reads that for achievements).
bool session_hardcore(bool wants_hardcore, bool on_link_core);

// The life of one link, as the app checks it every frame (pure, so it can be tested).
struct LinkSideView {
    bool gone = false;     // turned off, ended, or failed to start again
    bool on_link = false;  // running on the link core, no restart under way
    bool missed = false;   // started again, but not on the link core
    NetplayState state = NetplayState::Waiting;
};
struct LinkView {
    bool joined = false;        // both run on the link core: the cable is drawn
    bool talking = false;       // RetroArch said both are linked
    double since_yes = 0;       // seconds since the player said yes
    double since_host_run = -1; // seconds since the host runs on the link core (-1: not yet)
};
enum class LinkStep {
    Keep,        // nothing to do now
    Join,        // both run on the link core: draw the cable
    Talk,        // RetroArch says both are linked
    PartnerLeft, // one linked game is gone: the link ends, the other comes back on mGBA
    Failed,      // the link was not made: the link ends, both on mGBA
    Lost,        // RetroArch says the other game went away: the link ends
};
inline constexpr double kLinkTalkTimeout = 60.0;   // from the host running on gpSP to both linked
inline constexpr double kLinkOuterTimeout = 180.0; // from the yes, whatever happens (a restart never stays pending)
LinkStep gen3_link_step(const LinkView& link, const LinkSideView& host, const LinkSideView& client);
// When the wait for the link (kLinkTalkTimeout, LinkView::since_host_run) starts: once the host runs
// on the link core. When the host is a cart started connected, its partner still has to save,
// quit and start again first: the wait starts once the partner has started again on the link core
// (until then only kLinkOuterTimeout bounds it).
bool link_wait_starts(bool host_on_link, bool client_started_on_link, bool cart_hosted);

// The plan for a cable between two running Game Boy Advance games.
struct Gen3Side {
    uint64_t game = 0;
    std::string id;
    bool live = false;           // booting or running, not turning off, no restart under way
    bool has_cable = false;
    bool commands = false;       // it runs with the command interface: its block rule was verified
};
enum class Gen3Refusal {
    None,
    NotGen3,     // one of them is not a Game Boy Advance game (a Game Boy game never links to one)
    Same,        // the same handheld twice
    NotLive,     // turning off, restarting, ended
    HasCable,    // one already has a cable
    NoBlockRule, // no verified block rule: no netplay host may listen
    NoCore,      // the installed runtime has no gpSP
};
Gen3Refusal gen3_link_refusal(const Gen3Side& a, const Gen3Side& b, bool have_link_core);

// A Game Boy Advance cart started connected to a running Game Boy Advance game (`partner`): the
// cart starts at once on the link core and hosts the link (it is the one that leads in the Cable
// Club); the running game restarts on the link core and joins it as the client once the host
// listens. Nothing starts or restarts when it is refused (the same rules as a cable between two
// running games; the cart has no cable yet and runs under the same block rule as its partner).
struct Gen3StartPlan {
    Gen3Refusal refusal = Gen3Refusal::None;
    NetplayRole cart = NetplayRole::None;    // Host, unless refused
    NetplayRole partner = NetplayRole::None; // Client, unless refused (it restarts for the link)
};
Gen3StartPlan plan_gen3_start(const std::string& cart_id, const Gen3Side& partner, bool have_link_core);
// The link that start makes, once the cart has started: the cart's handheld hosts, the partner is
// the client ({0, 0} when the plan was refused).
struct Gen3Pair {
    uint64_t host = 0, client = 0;
};
Gen3Pair gen3_start_pair(const Gen3StartPlan& plan, uint64_t cart, uint64_t partner);

// What happens to a linked pair when one of its games is gone (turned off, crashed, failed to
// restart) or the link was not made in time: every game of the pair still running on the link
// core restarts on mGBA, unless the app is closing.
bool partner_returns(bool partner_live, bool partner_on_link_core, bool partner_turning_off, bool closing);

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
// `owned`: the save's owned Pokédex count (-1 unknown or unreadable: warned, to be safe).
// `signed_in`: an account with achievements on.
CatchWarning catch_em_all_warning(const std::string& game_id, int owned, bool signed_in);
// Of the games about to link (game id, save id), the ones to ask about on the Game Boy cable:
// not a Game Boy Advance game (its own link dialog tells it), not empty, not a save already told
// this run. Only the games whose warning is not None are kept by the caller.
struct CatchGame {
    std::string game, save;
};
std::vector<CatchGame> catch_questions(const std::vector<CatchGame>& games, const std::vector<std::string>& told);

} // namespace pv::app
