// Unpacking the downloaded .7z archives of the game runtime with the 7z decoder of the LZMA SDK
// (third_party/lzma-sdk), the same on every Windows version. The archive is decoded as a stream:
// only the decoders' dictionaries and a few buffers are in memory, never a whole solid block.
#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <filesystem>
#include <string>
#include <vector>

namespace pv::platform {

struct UnpackOutcome {
    bool ok = false;
    bool cancelled = false;
    std::string detail; // technical text for the Details box
    bool timed_out = false; // still unpacking after the time limit: stopped
};

// Unpacks the .7z `archive` into the existing folder `dest`, dropping `strip` leading folders of
// every path (an entry with no more than that is left out). With `members`, only those paths (as
// they are inside the archive; a folder brings everything in it), and a member the archive does
// not hold fails it. Every path is checked before anything is written: an absolute path, a drive
// letter, `..` or a name Windows reserves fails the whole unpacking. Every file is checked against
// its CRC-32. A solid block is decoded only up to the last file that is wanted. A set `cancel`
// stops it at once; a half-unpacked `dest` is the caller's to remove. `tick` is called about ten
// times a second while it runs, so the caller can tell how far it got. Still unpacking after
// `timeout_seconds`, it stops and fails.
constexpr int kUnpackTimeoutSeconds = 20 * 60;
UnpackOutcome unpack_archive(const std::filesystem::path& archive, const std::filesystem::path& dest, int strip,
                             const std::vector<std::string>& members, const std::atomic<bool>& cancel,
                             const std::function<void()>& tick = {}, int timeout_seconds = kUnpackTimeoutSeconds);

// Where an archive entry called `name` goes below the destination, with `strip` leading folders
// dropped: Ok with the relative path ('/' between folders) in `rel`, Skip when nothing is left
// after the strip, Unsafe when the name could reach outside the destination or is no valid
// Windows name ('/' and '\' both separate folders).
enum class EntryPath { Ok, Skip, Unsafe };
EntryPath archive_entry_path(const std::string& name, int strip, std::string* rel);

// The size of the decoders' read and copy buffers (1 MB). Tests make it small, so the buffers
// fill and refill many times over a small archive.
void set_unpack_buffer_size(size_t bytes);

// How often `tick` is called while unpacking, in milliseconds (100; a negative value sets that
// again). Tests set 0: a tick after every buffer.
void set_unpack_tick_interval(int ms);

} // namespace pv::platform
