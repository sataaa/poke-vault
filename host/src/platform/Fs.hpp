// File helpers shared by every layer. Portable (std::filesystem), with the
// Win32 calls needed for durable atomic replacement on Windows.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace pv::platform {

namespace fs = std::filesystem;

std::string read_text(const fs::path& p);
std::vector<uint8_t> read_bytes(const fs::path& p, bool* ok = nullptr);
// Files read whole through read_bytes since the program started (every thread), and their bytes.
struct ReadCount {
    uint64_t files = 0, bytes = 0;
};
ReadCount read_count();
// The last `max` bytes of a file (all of it when it is smaller).
bool read_tail(const fs::path& p, uint64_t max, std::vector<uint8_t>* out);
// The first `n` bytes of a file (fewer when it is smaller).
bool read_head(const fs::path& p, size_t n, std::vector<uint8_t>* out);
// `n` bytes from offset `at` (fewer at the end of the file). False when the file cannot be opened.
bool read_range(const fs::path& p, uint64_t at, size_t n, std::vector<uint8_t>* out);

// Writes `data` to `<target>.tmp`, flushes it to disk, then renames it over
// `target` in one step, so readers see either the old or the new file.
bool write_file_atomic(const fs::path& target, const void* data, size_t size, std::string* err = nullptr);
bool write_text_atomic(const fs::path& target, const std::string& text, std::string* err = nullptr);

// Its two halves: the new file beside the target, then its rename over the target.
bool write_temporary(const fs::path& target, const void* data, size_t size, std::string* err = nullptr);
bool replace_with_temporary(const fs::path& target, std::string* err = nullptr);
// One try of the above; `held`: it failed because something else has the file open for now
// (a sharing violation or access denied), so a later try may work.
bool replace_with_temporary_once(const fs::path& target, bool* held, std::string* err = nullptr);
void remove_temporary(const fs::path& target);

// Replaces several files, all or none. Every new file is written and flushed first; only
// then is the first target replaced. When one cannot be replaced, the ones before it get
// their previous bytes back (or are removed, if there was no file).
struct FileChange {
    fs::path target;
    std::vector<uint8_t> data;
};
struct FilesWritten {
    bool ok = false;
    int failed = -1; // index of the change that failed
    std::string error;
    std::vector<int> not_restored; // changes that stayed although the whole failed
};
using ReplaceStep = std::function<bool(const fs::path& target, std::string* err)>;
FilesWritten write_files_together(const std::vector<FileChange>& changes,
                                  const ReplaceStep& replace = replace_with_temporary);

// %LOCALAPPDATA% (Windows) or $HOME/.local/share elsewhere.
fs::path local_app_data();
// Folder holding the running executable.
fs::path exe_dir();

std::string path_utf8(const fs::path& p);
fs::path path_from_utf8(const std::string& s);

// Local time as "YYYYMMDD-HHMMSS".
std::string timestamp_compact();
// Local time as "YYYY-MM-DD HH:MM".
std::string timestamp_human();

} // namespace pv::platform
