// Where the host keeps its data. Everything lives under one root,
// %LOCALAPPDATA%\PokeVault by default; only the saves folder can be moved elsewhere.
#pragma once

#include <filesystem>
#include <string>

namespace pv::app {

namespace fs = std::filesystem;

struct DataPaths {
    fs::path root;
    fs::path saves_dir; // chosen by the player in Settings; empty: <root>\saves

    fs::path saves() const { return saves_dir.empty() ? default_saves() : saves_dir; }
    fs::path default_saves() const { return root / "saves"; }
    // Saves of games that have one of their own, not a Game Boy's: <root>\gamedata\<gameId>\.
    fs::path gamedata(const std::string& game_id) const { return root / "gamedata" / game_id; }
    fs::path sessions() const { return root / "sessions"; }
    fs::path quarantine() const { return root / "quarantine"; }
    fs::path logs() const { return root / "logs"; }
    fs::path config() const { return root / "config.json"; }
    fs::path library() const { return root / "library.json"; }
    fs::path host_log() const { return logs() / "host.log"; }
    // The player's own themes, one folder each: <root>\themes\<id>\theme.json.
    fs::path themes() const { return root / "themes"; }

    // The default root, %LOCALAPPDATA%\PokeVault.
    static DataPaths standard();
};

} // namespace pv::app
