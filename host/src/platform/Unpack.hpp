// Unpacking the downloaded archives (.7z, .zip) with the tar.exe that ships with Windows
// (bsdtar), so the app needs no archive library of its own.
#pragma once

#include <atomic>
#include <functional>
#include <filesystem>
#include <string>
#include <vector>

namespace pv::platform {

struct UnpackOutcome {
    bool ok = false;
    bool cancelled = false;
    std::string detail; // technical text for the Details box
    bool timed_out = false; // tar.exe was still running after the time limit and was ended
};

// Unpacks `archive` into the existing folder `dest`, dropping `strip` leading folders of every
// path. With `members`, only those paths (as they are inside the archive). A set `cancel` ends
// the unpacking at once; a half-unpacked `dest` is the caller's to remove. `tick` is called about
// ten times a second while it runs, so the caller can tell how far it got. tar.exe that is
// still running after `timeout_seconds` is ended (with everything it started) and the
// unpacking fails.
constexpr int kUnpackTimeoutSeconds = 20 * 60;
UnpackOutcome unpack_archive(const std::filesystem::path& archive, const std::filesystem::path& dest, int strip,
                             const std::vector<std::string>& members, const std::atomic<bool>& cancel,
                             const std::function<void()>& tick = {}, int timeout_seconds = kUnpackTimeoutSeconds);

} // namespace pv::platform
