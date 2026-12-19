// link-check -- checks of Poke Vault with real games, without a person.
//
//   link-check window ...    PokeVault.exe itself on a desktop nobody sees (window.cpp)
//   link-check clock ...     Gold's clock through the save library and the game runtime (clock.cpp)
//   link-check cable ...     two games in the game runtime on the app's link cable relay (cable.cpp)
//   link-check cable-saves . Gold, Silver and Crystal saves for those checks (cable.cpp)
//   link-check runtime ...   one game in the game runtime through CONTINUE, a save and a clean close
//                            (RuntimeJourney.cpp)
//   link-check saves-scale . what the save metadata costs with 10, 100 and 1,000 saves (saves_scale.cpp)
//   link-check ra-sets ...   the service's set list for one ROM, read only, with a copied account (ra_sets.cpp)
//   link-check journey ...   one library from a fresh install through setup, both cables, Stadium and
//                            Stadium 2 (window.cpp)
//
// Every game is muted. Exit code 0 only when every check passed.
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

#include "app/Catalogue.hpp"
#include "app/SaveLibrary.hpp"
#include "platform/Fs.hpp"

int window_main(int argc, char** argv); // window.cpp
int runtime_journey(int argc, char** argv, bool save_game);
int clock_main(int argc, char** argv); // clock.cpp
int cable_main(int argc, char** argv); // cable.cpp
int saves_scale_main(int argc, char** argv); // saves_scale.cpp
int ra_sets_main(int argc, char** argv); // ra_sets.cpp

int main(int argc, char** argv) {
    // Inherited by the games: a crash is an exit code, not a dialog on the desktop.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    const std::string mode = argc >= 2 ? argv[1] : "";
    // The save layouts of the games, as the app has them: the checks keep libraries of their own.
    {
        std::string err;
        pv::app::use_game_definitions(pv::app::parse_games_json(pv::platform::read_text(pv::platform::exe_dir() / "games.json"), &err));
        if (!err.empty()) fprintf(stderr, "%s\n", err.c_str());
    }
    if (mode == "runtime") return runtime_journey(argc, argv, true);
    if (mode == "window") return window_main(argc, argv);
    if (mode == "journey") { // a case of the window checks with options of its own
        std::vector<char*> args = {argv[0], (char*)"window", (char*)"journey"};
        for (int i = 2; i < argc; i++) args.push_back(argv[i]);
        return window_main((int)args.size(), args.data());
    }
    if (mode == "clock") return clock_main(argc, argv);
    if (mode == "cable" || mode == "cable-saves") return cable_main(argc, argv);
    if (mode == "saves-scale") return saves_scale_main(argc, argv);
    if (mode == "ra-sets") return ra_sets_main(argc, argv);
    fprintf(stderr, "usage: link-check window|journey|clock|cable|cable-saves|runtime|saves-scale ...\n"
                    "  (each mode says what it needs when it is started without arguments)\n");
    return 2;
}
