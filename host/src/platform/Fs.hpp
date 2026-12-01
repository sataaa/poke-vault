// File helpers shared by every layer. Portable (std::filesystem), with the
// Win32 calls needed for durable atomic replacement on Windows.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace pv::platform {

namespace fs = std::filesystem;

std::string read_text(const fs::path& p);
std::vector<uint8_t> read_bytes(const fs::path& p, bool* ok = nullptr);

// Writes `data` to `<target>.tmp`, flushes it to disk, then renames it over
// `target` in one step, so readers see either the old or the new file.
bool write_file_atomic(const fs::path& target, const void* data, size_t size, std::string* err = nullptr);
bool write_text_atomic(const fs::path& target, const std::string& text, std::string* err = nullptr);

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
