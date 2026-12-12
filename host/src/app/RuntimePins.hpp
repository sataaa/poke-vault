// The game runtime as the app pins it (protocol/runtime.json): which official RetroArch and
// core files setup downloads, and the SHA-256 of each archive and of every program inside.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace pv::app {

struct PinnedArchive {
    std::string name;   // file name, also its name in an offline folder: "RetroArch.7z"
    std::string url;
    uint64_t size = 0;
    std::string sha256;
    std::string root;   // the folder everything sits in inside the archive; dropped when unpacking
    bool unpack_all = true; // false: only `files`
    uint64_t unpacked_size = 0;
    uint64_t unpacked_files = 0;
    // Paths inside the install folder ('/'-separated) and their SHA-256: every program we may run.
    std::vector<std::pair<std::string, std::string>> files;

    std::string member(const std::string& rel) const { return root.empty() ? rel : root + "/" + rel; }
    bool holds(const std::string& rel) const;
};

struct RuntimeCredit {
    std::string name, licence, source;
};

struct RuntimePins {
    int set_version = 0; // a newer set shipped with the app offers Update
    std::string name;    // "RetroArch 1.22.2"
    std::string version; // "1.22.2"
    std::string executable;
    std::vector<std::pair<std::string, std::string>> cores; // core id -> path in the install folder
    std::vector<PinnedArchive> archives;
    std::vector<RuntimeCredit> credits;

    uint64_t download_size() const;
    uint64_t installed_size() const;
    uint64_t installed_files() const;
    const PinnedArchive* archive_of(const std::string& rel) const;
};

// Parses and checks runtime.json. False with `err` when anything is missing or odd: a pin that
// is not 64 hex digits, an address that is not https (plain http only to this computer, for
// tests), a path that leaves the install folder, a program or core that no archive holds.
bool parse_runtime_pins(const std::string& text, RuntimePins* out, std::string* err);

bool is_sha256_hex(const std::string& s);
bool is_safe_relative_path(const std::string& rel);

} // namespace pv::app
