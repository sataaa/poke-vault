// What every file of the unit tests uses: the checks and their counts (one set for the whole
// program), and the folder the tests keep their files in. test_main.cpp runs the tests, one at a time.
#pragma once

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

inline int g_failed = 0, g_checks = 0;
inline const char* g_test = "";
inline std::string g_skipped; // why the running test did nothing; empty when it ran

// Leaves a test out that needs something this run was not given: it is reported as skipped, not
// ok. Something given but unusable is a failed CHECK instead.
#define SKIP(why)                                                                          \
    do {                                                                                   \
        g_skipped = (why);                                                                 \
        return;                                                                            \
    } while (0)

#define CHECK(cond)                                                                        \
    do {                                                                                   \
        g_checks++;                                                                        \
        if (!(cond)) {                                                                     \
            g_failed++;                                                                    \
            printf("  FAIL %s:%d [%s] %s\n", __FILE__, __LINE__, g_test, #cond);           \
        }                                                                                  \
    } while (0)

// CHECK, naming what it was about when it fails.
#define CHECK_MSG(cond, what)                                                              \
    do {                                                                                   \
        g_checks++;                                                                        \
        if (!(cond)) {                                                                     \
            g_failed++;                                                                    \
            printf("  FAIL %s:%d [%s] %s (%s)\n", __FILE__, __LINE__, g_test, #cond,       \
                   std::string(what).c_str());                                             \
        }                                                                                  \
    } while (0)

inline fs::path g_tmp_root;

inline fs::path fresh_dir(const char* name) {
    fs::path d = g_tmp_root / name;
    std::error_code ec;
    fs::remove_all(d, ec);
    fs::create_directories(d);
    return d;
}

inline void write_file(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary);
    f << s;
}
