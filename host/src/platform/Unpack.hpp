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
};

// Unpacks `archive` into the existing folder `dest`, dropping `strip` leading folders of every
// path. With `members`, only those paths (as they are inside the archive). A set `cancel` ends
// the unpacking at once; a half-unpacked `dest` is the caller's to remove. `tick` is called about
// ten times a second while it runs, so the caller can tell how far it got.
UnpackOutcome unpack_archive(const std::filesystem::path& archive, const std::filesystem::path& dest, int strip,
                             const std::vector<std::string>& members, const std::atomic<bool>& cancel,
                             const std::function<void()>& tick = {});

} // namespace pv::platform
