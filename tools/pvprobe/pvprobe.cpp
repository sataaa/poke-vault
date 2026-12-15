// pvprobe -- small checks of Poke Vault's game runtime and of the saves it keeps.
//
//   pvprobe runtime --mute --runtime-dir DIR --rom FILE --save FILE --work DIR
//       starts the game runtime muted with a Red, Blue or Yellow ROM and a save, goes through
//       CONTINUE to the Pokemon Center and checks that it closes cleanly
//   pvprobe sav FILE...            what Red, Blue or Yellow saves hold: party, boxes, items, checksums
//   pvprobe sav-diff FILE FILE     the same for two saves, what differs, and where their bytes differ
//
// Exit code 0 when every check passed.
// Build: tools/pvprobe/build.sh (MSVC, C++20). The runtime check shares the
// host's command client and the player used by link-check.

#define _CRT_SECURE_NO_WARNINGS
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "platform/Fs.hpp"

namespace fs = std::filesystem;

static void say(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
}

static std::vector<uint8_t> read_bytes(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

struct Options {
    std::vector<std::string> positional;
};

// ---------------------------------------------------------------------------
// saves of Red, Blue and Yellow
// ---------------------------------------------------------------------------

static std::string gen1_text(const std::vector<uint8_t>& d, size_t off, size_t len) {
    std::string out;
    for (size_t i = 0; i < len; i++) {
        uint8_t c = d[off + i];
        if (c == 0x50) break;
        if (c >= 0x80 && c <= 0x99) out += (char)('A' + c - 0x80);
        else if (c >= 0xA0 && c <= 0xB9) out += (char)('a' + c - 0xA0);
        else if (c >= 0xF6) out += (char)('0' + c - 0xF6);
        else if (c == 0x7F) out += ' ';
        else out += '?';
    }
    return out;
}

struct Gen1Mon {
    uint8_t species;
    uint8_t level;
    std::string ot;
    std::string nick;
};

static const int kGen1Boxes = 12, kGen1BoxBytes = 0x462;

struct Gen1Save {
    bool valid_size = false;
    bool checksum_ok = false;
    std::string player;
    uint16_t id = 0;
    std::vector<Gen1Mon> party;
    int current_box = 0;       // 0-11
    bool boxes_made = false;   // bit 7 of the box number: the game has changed boxes before
    std::vector<std::vector<Gen1Mon>> boxes; // the current one as the main data has it
    std::vector<std::pair<uint8_t, uint8_t>> bag, pc; // item, count
};

// A list of Pokemon: count, species and 0xFF, then the Pokemon, their trainers, their names.
static std::vector<Gen1Mon> gen1_mons(const std::vector<uint8_t>& d, size_t at, unsigned capacity, size_t size) {
    std::vector<Gen1Mon> out;
    const unsigned n = d[at];
    if (n > capacity) return out; // never used: 0xFF
    const size_t mons = at + 2 + capacity, trainers = mons + capacity * size, names = trainers + capacity * 11;
    for (unsigned i = 0; i < n; i++) {
        Gen1Mon m;
        m.species = d[at + 1 + i];
        m.level = d[mons + size * i + (size == 44 ? 0x21 : 0x03)];
        m.ot = gen1_text(d, trainers + 11 * i, 11);
        m.nick = gen1_text(d, names + 11 * i, 11);
        out.push_back(m);
    }
    return out;
}

static std::vector<std::pair<uint8_t, uint8_t>> gen1_items(const std::vector<uint8_t>& d, size_t at, unsigned capacity) {
    std::vector<std::pair<uint8_t, uint8_t>> out;
    for (unsigned i = 0; i < d[at] && i < capacity; i++) out.push_back({d[at + 1 + 2 * i], d[at + 2 + 2 * i]});
    return out;
}

static size_t gen1_box_offset(int box) { return (box < 6 ? 0x4000 : 0x6000) + (size_t)(box % 6) * kGen1BoxBytes; }

static bool gen1_checksum_ok(const std::vector<uint8_t>& d) {
    uint8_t sum = 0;
    for (size_t i = 0x2598; d.size() == 0x8000 && i < 0x3523; i++) sum = (uint8_t)(sum + d[i]);
    return d.size() == 0x8000 && (uint8_t)~sum == d[0x3523];
}

static Gen1Save gen1_read(const fs::path& p) {
    Gen1Save s;
    std::vector<uint8_t> d = read_bytes(p);
    if (d.size() != 0x8000) return s;
    s.valid_size = true;
    s.checksum_ok = gen1_checksum_ok(d);
    s.player = gen1_text(d, 0x2598, 11);
    s.id = (uint16_t)(d[0x2605] << 8 | d[0x2606]);
    s.party = gen1_mons(d, 0x2F2C, 6, 44);
    s.current_box = d[0x284C] & 0x7F;
    s.boxes_made = (d[0x284C] & 0x80) != 0;
    for (int b = 0; b < kGen1Boxes; b++)
        s.boxes.push_back(b == s.current_box ? gen1_mons(d, 0x30C0, 20, 33)
                          : s.boxes_made     ? gen1_mons(d, gen1_box_offset(b), 20, 33)
                                             : std::vector<Gen1Mon>());
    s.bag = gen1_items(d, 0x25C9, 20);
    s.pc = gen1_items(d, 0x27E6, 50);
    return s;
}

static std::string mons_text(const std::vector<Gen1Mon>& mons) {
    std::string out;
    for (auto& m : mons) {
        char buf[96];
        snprintf(buf, sizeof buf, "%s%s #%02X L%u (OT %s)", out.empty() ? "" : ", ", m.nick.c_str(), m.species, m.level,
                 m.ot.c_str());
        out += buf;
    }
    return out.empty() ? "(empty)" : out;
}

static std::string items_text(const std::vector<std::pair<uint8_t, uint8_t>>& items) {
    std::string out;
    for (auto& i : items) {
        char buf[24];
        snprintf(buf, sizeof buf, "%s#%02X x%u", out.empty() ? "" : ", ", i.first, i.second);
        out += buf;
    }
    return out.empty() ? "(empty)" : out;
}

// What a save holds, one fact a line, so that two of them can be compared.
static std::vector<std::string> save_lines(const fs::path& p) {
    const Gen1Save s = gen1_read(p);
    if (!s.valid_size) return {"not a 32 KiB save"};
    std::vector<std::string> out;
    char buf[160];
    snprintf(buf, sizeof buf, "player %s, ID %05u, checksum %s", s.player.c_str(), s.id, s.checksum_ok ? "valid" : "WRONG");
    out.push_back(buf);
    out.push_back("party: " + mons_text(s.party));
    snprintf(buf, sizeof buf, "current box %d, boxes changed before: %s", s.current_box + 1, s.boxes_made ? "yes" : "no");
    out.push_back(buf);
    for (int b = 0; b < kGen1Boxes; b++)
        if (!s.boxes[(size_t)b].empty()) out.push_back("box " + std::to_string(b + 1) + ": " + mons_text(s.boxes[(size_t)b]));
    out.push_back("bag: " + items_text(s.bag));
    out.push_back("item PC: " + items_text(s.pc));
    const std::vector<uint8_t> d = read_bytes(p);
    std::string sums = "box checksums (the games never read them):";
    for (size_t bank : {(size_t)0x4000, (size_t)0x6000}) {
        uint8_t sum = 0;
        for (size_t i = 0; i < 6 * (size_t)kGen1BoxBytes; i++) sum = (uint8_t)(sum + d[bank + i]);
        snprintf(buf, sizeof buf, " bank %zu %02X, calculated %02X;", bank / 0x2000, d[bank + 6 * (size_t)kGen1BoxBytes], (uint8_t)~sum);
        sums += buf;
    }
    out.push_back(sums);
    return out;
}

static int cmd_sav(const Options& o) {
    if (o.positional.empty()) {
        say("usage: pvprobe sav FILE...");
        return 2;
    }
    bool ok = true;
    for (auto& f : o.positional) {
        say("%s", f.c_str());
        for (auto& line : save_lines(pv::platform::path_from_utf8(f))) say("  %s", line.c_str());
        const Gen1Save s = gen1_read(pv::platform::path_from_utf8(f));
        ok = ok && s.valid_size && s.checksum_ok;
    }
    return ok ? 0 : 1;
}

static int cmd_sav_diff(const Options& o) {
    if (o.positional.size() != 2) {
        say("usage: pvprobe sav-diff FILE FILE");
        return 2;
    }
    const fs::path a = pv::platform::path_from_utf8(o.positional[0]), b = pv::platform::path_from_utf8(o.positional[1]);
    const std::vector<std::string> la = save_lines(a), lb = save_lines(b);
    for (auto& l : la) say("%s %s", std::count(lb.begin(), lb.end(), l) ? "  both  " : "  first ", l.c_str());
    for (auto& l : lb)
        if (!std::count(la.begin(), la.end(), l)) say("  second %s", l.c_str());
    const std::vector<uint8_t> da = read_bytes(a), db = read_bytes(b);
    if (da.size() != db.size()) {
        say("sizes: %zu and %zu bytes", da.size(), db.size());
        return 1;
    }
    // Differences less than 16 bytes apart count as one range.
    size_t count = 0;
    for (size_t i = 0; i < da.size();) {
        if (da[i] == db[i]) {
            i++;
            continue;
        }
        size_t last = i, n = 0;
        for (size_t j = i; j < da.size() && j < last + 16; j++)
            if (da[j] != db[j]) {
                last = j;
                n++;
            }
        say("  bytes 0x%04zX-0x%04zX: %zu differ", i, last, n);
        count += n;
        i = last + 1;
    }
    say("%zu bytes differ", count);
    return count ? 1 : 0;
}

int runtime_journey(int argc, char** argv, bool save_game);

static int usage() {
    printf("pvprobe\n"
           "  pvprobe runtime --mute --runtime-dir DIR --rom FILE --save FILE --work DIR\n"
           "  pvprobe sav FILE...\n"
           "  pvprobe sav-diff FILE FILE\n");
    return 2;
}

int main(int argc, char** argv) {
    // A missing DLL or a crash becomes an exit code instead of a dialog on the desktop.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    if (argc < 2) return usage();
    const std::string cmd = argv[1];
    if (cmd == "runtime") return runtime_journey(argc, argv, false);
    Options o;
    for (int i = 2; i < argc; i++) {
        if (std::string(argv[i]).rfind("--", 0) == 0) {
            printf("pvprobe %s: unknown option %s (run pvprobe without arguments for usage)\n", cmd.c_str(), argv[i]);
            return 2;
        }
        o.positional.push_back(argv[i]);
    }
    if (cmd == "sav") return cmd_sav(o);
    if (cmd == "sav-diff") return cmd_sav_diff(o);
    printf("unknown command %s\n", cmd.c_str());
    return usage();
}
