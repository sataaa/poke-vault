// link-check -- checks of Poke Vault with real games, without a person.
//
//   link-check window ...    PokeVault.exe itself on a desktop nobody sees (window.cpp)
//   link-check clock ...     Gold's clock through the save library and the game runtime (clock.cpp)
//   link-check cable ...     two games in the game runtime on the app's link cable relay (cable.cpp)
//   link-check cable-saves . Gold, Silver and Crystal saves for those checks (cable.cpp)
//   link-check runtime ...   one game in the game runtime through CONTINUE, a save and a clean close
//                            (RuntimeJourney.cpp)
//
// Every game is muted. Exit code 0 only when every check passed.
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <string>

int window_main(int argc, char** argv); // window.cpp
int runtime_journey(int argc, char** argv, bool save_game);
int clock_main(int argc, char** argv); // clock.cpp
int cable_main(int argc, char** argv); // cable.cpp

int main(int argc, char** argv) {
    // Inherited by the games: a crash is an exit code, not a dialog on the desktop.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    const std::string mode = argc >= 2 ? argv[1] : "";
    if (mode == "runtime") return runtime_journey(argc, argv, true);
    if (mode == "window") return window_main(argc, argv);
    if (mode == "clock") return clock_main(argc, argv);
    if (mode == "cable" || mode == "cable-saves") return cable_main(argc, argv);
    fprintf(stderr, "usage: link-check window|clock|cable|cable-saves|runtime ...\n"
                    "  (each mode says what it needs when it is started without arguments)\n");
    return 2;
}
