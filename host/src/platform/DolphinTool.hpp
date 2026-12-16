// DolphinTool.exe, the official Dolphin's command-line tool, run to tell GameCube discs apart.
//
// Every command that reads or writes a user folder ("verify", "convert") gets one with -u, so
// the player's own Dolphin settings (registry, %APPDATA%) are never touched; "header" has no
// user folder at all, and runs with APPDATA and LOCALAPPDATA pointed into the work folder too.
// A command without -u that is not "header" is refused here.
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace pv::platform {

struct ToolRun {
    bool ok = false;      // started and ended with exit code 0
    unsigned long code = 0;
    std::string output;   // what it printed (stdout and stderr)
    std::string error;    // why it did not run, or ended late
};

// Runs `tool` with `args` (UTF-8), its output into a file in `work` (removed afterwards), at most
// `timeout_ms`; ended with everything it started when late, or as soon as `cancel` says so. The
// child inherits only its output file and sees APPDATA and LOCALAPPDATA inside `work`.
ToolRun run_dolphin_tool(const std::filesystem::path& tool, const std::vector<std::string>& args, const std::filesystem::path& work,
                         unsigned timeout_ms, const std::function<bool()>& cancel = {});

// An environment ("NAME=value" entries) with APPDATA and LOCALAPPDATA (any case) replaced by
// `roaming` and `local`, added when missing.
std::vector<std::string> isolated_environment(const std::vector<std::string>& env, const std::string& roaming, const std::string& local);

// Whether these arguments keep DolphinTool inside a user folder of ours (see above).
bool dolphin_tool_args_isolated(const std::vector<std::string>& args);

} // namespace pv::platform
