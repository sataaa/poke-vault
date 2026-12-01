// Where the host keeps its data. Everything lives under one root,
// %LOCALAPPDATA%\PokeVault by default.
#pragma once

#include <filesystem>
#include <string>

namespace pv::app {

namespace fs = std::filesystem;

struct DataPaths {
    fs::path root;

    fs::path saves() const { return root / "saves"; }
    fs::path sessions() const { return root / "sessions"; }
    fs::path quarantine() const { return root / "quarantine"; }
    fs::path logs() const { return root / "logs"; }
    fs::path config() const { return root / "config.json"; }
    fs::path library() const { return root / "library.json"; }
    fs::path host_log() const { return logs() / "host.log"; }

    // The default root, %LOCALAPPDATA%\PokeVault.
    static DataPaths standard();
};

} // namespace pv::app
