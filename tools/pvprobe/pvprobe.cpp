// pvprobe -- host-side test harness for Poke Vault spokes.
//
// It does what the host's platform layer will do:
// creates each instance's pipe, frame mapping and frame event, spawns the
// game in a kill-on-close job object with CWD = its install folder, runs the
// pvproto handshake, and then drives the game: pads, input scripts, volume,
// SAVE_FLUSH and EXIT. It dumps frames to PNG and relays link packets between
// two instances unchanged. It also checks the spoke obligations: no
// visible window, no network endpoints, nothing written to the install folder,
// heartbeat, frame rate and shutdown time.
//
//   pvprobe boot <gameId> [--frames N] [--dump] [--dump-at F,F,...] [--expect-hash F:HASH,...]
//                [--pads F:BUTTONS:DUR,...] [--script FILE] [--save SAV] [--rom ROM]
//                [--install DIR] [--out DIR] [--volume 0-100] [--bad-version] [--drop-pipe]
//                [--rtc-check]
//   pvprobe boot pokestadium [--steps FILE|-] [--refs DIR] [--crash]
//                [--save SAV] [--rom ROM] [--install DIR] [--out DIR] [--volume 0-100|--mute]
//                [--bad-version] [--drop-pipe]
//   (timed steps instead of frame numbers, see "Nintendo 64 games" below)
//   pvprobe link <gameA> <gameB> [--saves SAV_A SAV_B] [--detach-at F]
//                [--install-root DIR] [--out DIR] [--volume 0-100|--mute]
//   (plays one trade; --detach-at pulls the cable when both games reached frame F)
//
// Buttons use the --input letters: U D L R A B S(tart) T(select).
// Exit code 0 when every check passed.
//
// Build: tools/pvprobe/build.sh (MSVC, C++17, links iphlpapi). Single file on
// purpose: it is the seed of the host's platform/ layer. Only the automated
// player for `link` is shared, with tools/link-check.

#define _CRT_SECURE_NO_WARNINGS
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00 /* Windows 10: CancelIoEx etc. */
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "Gen1Player.hpp"
#include "pvproto.h"

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// small helpers
// ---------------------------------------------------------------------------

static std::mutex g_print_mutex;
static int g_failures = 0;

static void say(const char* fmt, ...) {
    std::lock_guard<std::mutex> lock(g_print_mutex);
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
}

static void check(bool ok, const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (!ok) g_failures++;
    say("[%s] %s", ok ? "PASS" : "FAIL", buf);
}

static std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), NULL, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

static std::string win_error(DWORD code) {
    char buf[256] = {0};
    DWORD n = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, code, 0, buf,
                             (DWORD)sizeof(buf), NULL);
    while (n > 0 && (buf[n - 1] == '\r' || buf[n - 1] == '\n')) buf[--n] = '\0';
    return std::string(buf) + " (" + std::to_string((unsigned long)code) + ")";
}

static double now_ms() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

static fs::path exe_dir() {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(NULL, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    return fs::path(std::wstring(buf, n)).parent_path();
}

static fs::path local_app_data() {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    if (n == 0) return fs::temp_directory_path();
    return fs::path(std::wstring(buf, n));
}

static std::string read_text(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static std::vector<uint8_t> read_bytes(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

static std::string trim(std::string s) {
    while (!s.empty() && (unsigned char)s.back() <= ' ') s.pop_back();
    size_t i = 0;
    while (i < s.size() && (unsigned char)s[i] <= ' ') i++;
    return s.substr(i);
}

static std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) {
            if (!trim(cur).empty()) out.push_back(trim(cur));
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!trim(cur).empty()) out.push_back(trim(cur));
    return out;
}

static std::vector<uint64_t> parse_frame_list(const std::string& s) {
    std::vector<uint64_t> v;
    for (auto& t : split(s, ',')) v.push_back(strtoull(t.c_str(), NULL, 10));
    return v;
}

// --input letters -> pvproto pad bits
static uint32_t pad_from_letters(const std::string& s) {
    uint32_t b = 0;
    for (char c : s) {
        switch (c) {
        case 'U': b |= PV_PAD_UP; break;
        case 'D': b |= PV_PAD_DOWN; break;
        case 'L': b |= PV_PAD_LEFT; break;
        case 'R': b |= PV_PAD_RIGHT; break;
        case 'A': b |= PV_PAD_A; break;
        case 'B': b |= PV_PAD_B; break;
        case 'S': b |= PV_PAD_START; break;
        case 'T': b |= PV_PAD_SELECT; break;
        default: break;
        }
    }
    return b;
}

// ---------------------------------------------------------------------------
// games.json (just enough to read exe / romFile of one game)
// ---------------------------------------------------------------------------

struct CatalogEntry {
    std::string id, exe, rom_file, platform;
};

static std::string json_string_field(const std::string& text, size_t from, size_t to, const char* key) {
    std::string k = std::string("\"") + key + "\"";
    size_t p = text.find(k, from);
    if (p == std::string::npos || p >= to) return "";
    p = text.find(':', p + k.size());
    if (p == std::string::npos) return "";
    p = text.find('"', p);
    if (p == std::string::npos) return "";
    size_t e = text.find('"', p + 1);
    return text.substr(p + 1, e - p - 1);
}

static bool catalog_lookup(const fs::path& catalog, const std::string& id, CatalogEntry* out) {
    std::string text = read_text(catalog);
    if (text.empty()) return false;
    std::string needle = "\"id\": \"" + id + "\"";
    size_t p = text.find(needle);
    if (p == std::string::npos) return false;
    size_t next = text.find("\"id\":", p + needle.size());
    if (next == std::string::npos) next = text.size();
    out->id = id;
    out->exe = json_string_field(text, p, next, "exe");
    out->rom_file = json_string_field(text, p, next, "romFile");
    out->platform = json_string_field(text, p, next, "platform");
    return !out->exe.empty() && !out->rom_file.empty();
}

static fs::path find_catalog() {
    for (fs::path p : {exe_dir() / "games.json", exe_dir() / ".." / "protocol" / "games.json"}) {
        if (fs::exists(p)) return p;
    }
    return fs::path();
}

// ---------------------------------------------------------------------------
// PNG writer (stored deflate blocks; no dependencies)
// ---------------------------------------------------------------------------

static uint32_t crc32_update(uint32_t crc, const uint8_t* d, size_t n) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        init = true;
    }
    crc ^= 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) crc = table[(crc ^ d[i]) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

static void put_be32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back((uint8_t)(x >> 24));
    v.push_back((uint8_t)(x >> 16));
    v.push_back((uint8_t)(x >> 8));
    v.push_back((uint8_t)x);
}

static void png_chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    put_be32(out, (uint32_t)data.size());
    std::vector<uint8_t> td(type, type + 4);
    td.insert(td.end(), data.begin(), data.end());
    out.insert(out.end(), td.begin(), td.end());
    put_be32(out, crc32_update(0, td.data(), td.size()));
}

static bool write_png_bgra(const fs::path& path, const uint8_t* bgra, uint32_t w, uint32_t h, uint32_t stride) {
    std::vector<uint8_t> raw;
    raw.reserve((size_t)h * (w * 4 + 1));
    for (uint32_t y = 0; y < h; y++) {
        raw.push_back(0);
        const uint8_t* row = bgra + (size_t)y * stride;
        for (uint32_t x = 0; x < w; x++) {
            raw.push_back(row[x * 4 + 2]);
            raw.push_back(row[x * 4 + 1]);
            raw.push_back(row[x * 4 + 0]);
            raw.push_back(255);
        }
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    size_t pos = 0;
    do {
        size_t n = std::min<size_t>(65535, raw.size() - pos);
        bool last = pos + n == raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back((uint8_t)n);
        z.push_back((uint8_t)(n >> 8));
        z.push_back((uint8_t)~n);
        z.push_back((uint8_t)(~n >> 8));
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
    } while (pos < raw.size());
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    put_be32(z, (b << 16) | a);
    std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    std::vector<uint8_t> ihdr;
    put_be32(ihdr, w);
    put_be32(ihdr, h);
    ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0});
    png_chunk(png, "IHDR", ihdr);
    png_chunk(png, "IDAT", z);
    png_chunk(png, "IEND", {});
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream f(path, std::ios::binary);
    f.write((const char*)png.data(), (std::streamsize)png.size());
    return (bool)f;
}

// Same hash as the runtime's --dump-frames log line ("[AUTO] Frame N hash: X").
static uint32_t frame_hash(const uint8_t* bgra, uint32_t w, uint32_t h) {
    uint32_t hash = 0;
    for (uint32_t i = 0; i < w * h; i++) {
        uint32_t px;
        memcpy(&px, bgra + i * 4, 4);
        hash = (hash * 33) ^ px;
    }
    return hash;
}

// ---------------------------------------------------------------------------
// Gen 1 save check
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
};

struct Gen1Save {
    bool valid_size = false;
    bool checksum_ok = false;
    std::string player;
    std::vector<Gen1Mon> party;
};

static Gen1Save gen1_read(const fs::path& p) {
    Gen1Save s;
    std::vector<uint8_t> d = read_bytes(p);
    if (d.size() != 0x8000) return s;
    s.valid_size = true;
    uint8_t sum = 0;
    for (size_t i = 0x2598; i < 0x3523; i++) sum = (uint8_t)(sum + d[i]);
    s.checksum_ok = (uint8_t)~sum == d[0x3523];
    s.player = gen1_text(d, 0x2598, 11);
    unsigned n = d[0x2F2C];
    for (unsigned i = 0; i < n && i < 6; i++) {
        Gen1Mon m;
        m.species = d[0x2F2D + i];
        m.level = d[0x2F34 + 44 * i + 0x21];
        m.ot = gen1_text(d, 0x303C + 11 * i, 11);
        s.party.push_back(m);
    }
    return s;
}

static std::string party_text(const Gen1Save& s) {
    std::string out;
    for (auto& m : s.party) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%s#%02X L%u (OT %s)", out.empty() ? "" : ", ", m.species, m.level, m.ot.c_str());
        out += buf;
    }
    return out.empty() ? "(empty)" : out;
}

// ---------------------------------------------------------------------------
// cartridge clock (Gold, Silver, Crystal)
// ---------------------------------------------------------------------------

// The engine's <save stem>.rtc, little-endian (GBRTCPersistedState in runtime/src/gbrt.c).
#pragma pack(push, 1)
struct EngineRtc {
    uint32_t magic, version;
    uint64_t saved_unix_time, cycle_remainder;
    uint8_t s, m, h, dl, dh;
    uint8_t latched[5];
    uint8_t latch_state;
    uint8_t pad[5];
};
#pragma pack(pop)
static_assert(sizeof(EngineRtc) == 40, "engine .rtc layout");
static const uint32_t kEngineRtcMagic = 0x47525443;
static const uint64_t kRtcSeedBehind = 3600; // seconds

static bool is_gen2(const std::string& game) {
    return game == "pokegold" || game == "pokesilver" || game == "pokecrystal";
}

static fs::path rtc_path(const fs::path& save) {
    fs::path p = save;
    return p.replace_extension(".rtc");
}

// A clock at zero, last saved an hour ago: the game must boot with it at one hour.
static bool seed_rtc(const fs::path& p) {
    EngineRtc r = {};
    r.magic = kEngineRtcMagic;
    r.version = 1;
    r.saved_unix_time = (uint64_t)time(NULL) - kRtcSeedBehind;
    std::ofstream f(p, std::ios::binary);
    f.write((const char*)&r, sizeof r);
    f.close();
    return !f.fail();
}

// Without a save the game clears the clock itself at boot (TryLoadSaveData),
// so the check needs one: an empty save area with the two check bytes is enough.
static bool seed_gen2_save(const std::string& game, const fs::path& p) {
    std::vector<uint8_t> d(0x8000, 0); // the checksum of an all-zero save area is 0
    d[0x2008] = 99;
    d[game == "pokecrystal" ? 0x2D0F : 0x2D6B] = 127;
    std::ofstream f(p, std::ios::binary);
    f.write((const char*)d.data(), (std::streamsize)d.size());
    f.close();
    return !f.fail();
}

static void check_rtc(const std::string& id, const fs::path& p) {
    std::vector<uint8_t> d = read_bytes(p);
    EngineRtc r = {};
    bool ok = d.size() == sizeof r;
    if (ok) memcpy(&r, d.data(), sizeof r);
    ok = ok && r.magic == kEngineRtcMagic && r.version == 1;
    check(ok, "[%s] clock file written at flush (%zu bytes)", id.c_str(), d.size());
    if (!ok) return;
    uint64_t days = r.dl | (uint64_t)(r.dh & 1) << 8;
    uint64_t clock = ((days * 24 + r.h) * 60 + r.m) * 60 + r.s;
    check(clock >= kRtcSeedBehind, "[%s] clock seeded %llu s behind reads %llu s after the boot (at least %llu)",
          id.c_str(), (unsigned long long)kRtcSeedBehind, (unsigned long long)clock,
          (unsigned long long)kRtcSeedBehind);
}

// ---------------------------------------------------------------------------
// install-folder snapshot (the spoke must not write there)
// ---------------------------------------------------------------------------

using Snapshot = std::map<std::wstring, std::pair<uintmax_t, long long>>;

static Snapshot snapshot_dir(const fs::path& dir) {
    Snapshot s;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (!it->is_regular_file(ec)) {
            s[it->path().wstring()] = {0, 0};
            continue;
        }
        auto t = fs::last_write_time(it->path(), ec).time_since_epoch().count();
        s[it->path().wstring()] = {fs::file_size(it->path(), ec), (long long)t};
    }
    return s;
}

static std::vector<std::wstring> snapshot_diff(const Snapshot& a, const Snapshot& b) {
    std::vector<std::wstring> d;
    for (auto& kv : b) {
        auto it = a.find(kv.first);
        if (it == a.end() || it->second != kv.second) d.push_back(kv.first);
    }
    for (auto& kv : a)
        if (!b.count(kv.first)) d.push_back(kv.first + L" (deleted)");
    return d;
}

// ---------------------------------------------------------------------------
// process checks
// ---------------------------------------------------------------------------

struct WindowCount {
    DWORD pid;
    int visible;
    int total;
};

static BOOL CALLBACK count_windows(HWND hwnd, LPARAM lp) {
    WindowCount* wc = (WindowCount*)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == wc->pid) {
        wc->total++;
        if (IsWindowVisible(hwnd)) wc->visible++;
    }
    return TRUE;
}

static int visible_windows(DWORD pid) {
    WindowCount wc = {pid, 0, 0};
    EnumWindows(count_windows, (LPARAM)&wc);
    return wc.visible;
}

// TCP connections/listeners and UDP endpoints owned by pid (IPv4 + IPv6).
static int network_endpoints(DWORD pid, std::string* detail) {
    int count = 0;
    for (ULONG af : {AF_INET, AF_INET6}) {
        DWORD size = 0;
        GetExtendedTcpTable(NULL, &size, FALSE, af, TCP_TABLE_OWNER_PID_ALL, 0);
        std::vector<uint8_t> buf(size + 4096);
        size = (DWORD)buf.size();
        if (GetExtendedTcpTable(buf.data(), &size, FALSE, af, TCP_TABLE_OWNER_PID_ALL, 0) == NO_ERROR) {
            if (af == AF_INET) {
                auto* t = (MIB_TCPTABLE_OWNER_PID*)buf.data();
                for (DWORD i = 0; i < t->dwNumEntries; i++)
                    if (t->table[i].dwOwningPid == pid) {
                        count++;
                        *detail += " tcp4:" + std::to_string(ntohs((u_short)t->table[i].dwLocalPort));
                    }
            } else {
                auto* t = (MIB_TCP6TABLE_OWNER_PID*)buf.data();
                for (DWORD i = 0; i < t->dwNumEntries; i++)
                    if (t->table[i].dwOwningPid == pid) {
                        count++;
                        *detail += " tcp6:" + std::to_string(ntohs((u_short)t->table[i].dwLocalPort));
                    }
            }
        }
        size = 0;
        GetExtendedUdpTable(NULL, &size, FALSE, af, UDP_TABLE_OWNER_PID, 0);
        std::vector<uint8_t> ubuf(size + 4096);
        size = (DWORD)ubuf.size();
        if (GetExtendedUdpTable(ubuf.data(), &size, FALSE, af, UDP_TABLE_OWNER_PID, 0) == NO_ERROR) {
            if (af == AF_INET) {
                auto* t = (MIB_UDPTABLE_OWNER_PID*)ubuf.data();
                for (DWORD i = 0; i < t->dwNumEntries; i++)
                    if (t->table[i].dwOwningPid == pid) {
                        count++;
                        *detail += " udp4:" + std::to_string(ntohs((u_short)t->table[i].dwLocalPort));
                    }
            } else {
                auto* t = (MIB_UDP6TABLE_OWNER_PID*)ubuf.data();
                for (DWORD i = 0; i < t->dwNumEntries; i++)
                    if (t->table[i].dwOwningPid == pid) {
                        count++;
                        *detail += " udp6:" + std::to_string(ntohs((u_short)t->table[i].dwLocalPort));
                    }
            }
        }
    }
    return count;
}

// ---------------------------------------------------------------------------
// Instance: one spoke and its IPC objects
// ---------------------------------------------------------------------------

static const DWORD kWriteTimeoutMs = 2000;
static std::mutex g_relay_mutex; // held while the cable is plugged in or pulled, and for each relayed packet

struct Instance {
    std::string id, game;
    fs::path install_dir, exe, rom, save, log;
    bool n64 = false;
    HANDLE pipe = INVALID_HANDLE_VALUE, mapping = NULL, frame_event = NULL;
    HANDLE read_event = NULL, write_event = NULL, stop_event = NULL;
    void* view = NULL;
    PROCESS_INFORMATION pi = {};
    HANDLE job = NULL;
    std::thread reader;
    std::mutex write_mutex;
    std::atomic<bool> closed{false};
    std::atomic<int> heartbeats{0};
    std::atomic<uint64_t> heartbeat_seq{0};
    std::atomic<int> errors{0};
    std::atomic<int> rumbles{0};
    std::atomic<bool> fatal_error{false};
    std::atomic<uint64_t> link_in{0}, link_out{0};
    std::atomic<Instance*> peer{nullptr};
    std::mutex ack_mutex;
    std::condition_variable ack_cv;
    std::map<uint32_t, uint32_t> flush_acks;
    std::map<uint32_t, std::vector<uint8_t>> ram_data; // request_id -> bytes (empty: refused)
    std::vector<uint8_t> frame_buf = std::vector<uint8_t>(PV_FRAME_SLOT_BYTES);

    ~Instance() { close(); }

    bool create_ipc() {
        char pipe_name[PV_IPC_NAME_MAX], shm_name[PV_IPC_NAME_MAX], ev_name[PV_IPC_NAME_MAX];
        if (!pv_pipe_name(pipe_name, sizeof pipe_name, id.c_str()) ||
            !pv_frame_shm_name(shm_name, sizeof shm_name, id.c_str()) ||
            !pv_frame_event_name(ev_name, sizeof ev_name, id.c_str())) {
            say("bad instance id %s", id.c_str());
            return false;
        }
        pipe = CreateNamedPipeA(pipe_name, PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                                1 << 16, 1 << 16, 0, NULL);
        if (pipe == INVALID_HANDLE_VALUE) {
            say("CreateNamedPipe %s: %s", pipe_name, win_error(GetLastError()).c_str());
            return false;
        }
        mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, PV_FRAME_SHM_BYTES, shm_name);
        if (!mapping || GetLastError() == ERROR_ALREADY_EXISTS) {
            say("CreateFileMapping %s: %s", shm_name, win_error(GetLastError()).c_str());
            return false;
        }
        view = MapViewOfFile(mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, PV_FRAME_SHM_BYTES);
        frame_event = CreateEventA(NULL, FALSE, FALSE, ev_name);
        read_event = CreateEventA(NULL, TRUE, FALSE, NULL);
        write_event = CreateEventA(NULL, TRUE, FALSE, NULL);
        stop_event = CreateEventA(NULL, TRUE, FALSE, NULL);
        return view && frame_event && read_event && write_event && stop_event;
    }

    bool spawn(const std::vector<std::string>& extra) {
        job = CreateJobObjectW(NULL, NULL);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim = {};
        lim.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &lim, sizeof(lim));
        std::wstring cmd = L"\"" + exe.wstring() + L"\" --pv-instance " + widen(id) + L" --rom \"" + rom.wstring() +
                           L"\" --save \"" + save.wstring() + L"\"";
        for (auto& e : extra) cmd += L" " + widen(e);
        STARTUPINFOW si = {};
        si.cb = sizeof(si);
        std::vector<wchar_t> cmdbuf(cmd.begin(), cmd.end());
        cmdbuf.push_back(0);
        std::wstring cwd = install_dir.wstring();
        if (!CreateProcessW(NULL, cmdbuf.data(), NULL, NULL, FALSE, CREATE_SUSPENDED | CREATE_NO_WINDOW, NULL,
                            cwd.c_str(), &si, &pi)) {
            say("CreateProcess %ls: %s", exe.c_str(), win_error(GetLastError()).c_str());
            return false;
        }
        AssignProcessToJobObject(job, pi.hProcess);
        ResumeThread(pi.hThread);
        say("[%s] spawned pid %lu: %ls", id.c_str(), (unsigned long)pi.dwProcessId, cmd.c_str());
        return true;
    }

    bool connect(DWORD timeout_ms) {
        OVERLAPPED ov = {};
        ov.hEvent = read_event;
        ResetEvent(read_event);
        if (ConnectNamedPipe(pipe, &ov)) return true;
        DWORD err = GetLastError();
        if (err == ERROR_PIPE_CONNECTED) return true;
        if (err != ERROR_IO_PENDING) {
            say("ConnectNamedPipe: %s", win_error(err).c_str());
            return false;
        }
        HANDLE waits[2] = {read_event, pi.hProcess};
        DWORD w = WaitForMultipleObjects(2, waits, FALSE, timeout_ms);
        if (w != WAIT_OBJECT_0) {
            CancelIoEx(pipe, &ov);
            DWORD x = 0;
            GetOverlappedResult(pipe, &ov, &x, TRUE); // ov lives on this stack: wait out the cancel
            DWORD code = 0;
            if (w == WAIT_OBJECT_0 + 1) GetExitCodeProcess(pi.hProcess, &code);
            if (w == WAIT_OBJECT_0 + 1)
                say("[%s] game exited before connecting, code 0x%08lX%s", id.c_str(), (unsigned long)code,
                    code == 0xC0000135u ? " (a DLL is missing next to the exe)" : "");
            else
                say("[%s] game did not connect (timeout)", id.c_str());
            return false;
        }
        DWORD dummy;
        return GetOverlappedResult(pipe, &ov, &dummy, FALSE) != 0;
    }

    bool read_all(uint8_t* d, size_t n, DWORD timeout_ms) {
        size_t done = 0;
        while (done < n) {
            OVERLAPPED ov = {};
            ov.hEvent = read_event;
            ResetEvent(read_event);
            DWORD got = 0;
            if (!ReadFile(pipe, d + done, (DWORD)(n - done), NULL, &ov)) {
                if (GetLastError() != ERROR_IO_PENDING) return false;
                HANDLE waits[2] = {read_event, stop_event};
                if (WaitForMultipleObjects(2, waits, FALSE, timeout_ms) != WAIT_OBJECT_0) {
                    CancelIoEx(pipe, &ov);
                    GetOverlappedResult(pipe, &ov, &got, TRUE);
                    return false;
                }
            }
            if (!GetOverlappedResult(pipe, &ov, &got, TRUE) || got == 0) return false;
            done += got;
        }
        return true;
    }

    bool read_msg(PvMsgHeader* h, std::vector<uint8_t>* payload, DWORD timeout_ms) {
        uint8_t hdr[PV_MSG_HEADER_SIZE];
        if (!read_all(hdr, sizeof hdr, timeout_ms)) return false;
        *h = pv_decode_header(hdr);
        if (h->length > PV_MSG_MAX_PAYLOAD) return false;
        payload->assign(h->length, 0);
        return h->length == 0 || read_all(payload->data(), h->length, timeout_ms);
    }

    bool send(uint16_t type, const void* payload, size_t len, uint16_t flags = 0) {
        std::vector<uint8_t> buf(PV_MSG_HEADER_SIZE + len);
        pv_encode_header(buf.data(), (uint32_t)len, type, flags);
        if (len) memcpy(buf.data() + PV_MSG_HEADER_SIZE, payload, len);
        std::lock_guard<std::mutex> lock(write_mutex);
        size_t done = 0;
        while (done < buf.size()) {
            OVERLAPPED ov = {};
            ov.hEvent = write_event;
            ResetEvent(write_event);
            DWORD w = 0;
            if (!WriteFile(pipe, buf.data() + done, (DWORD)(buf.size() - done), NULL, &ov)) {
                if (GetLastError() != ERROR_IO_PENDING) return false;
                // A game that stops reading must not hang the main or relay thread.
                HANDLE waits[2] = {write_event, stop_event};
                if (WaitForMultipleObjects(2, waits, FALSE, kWriteTimeoutMs) != WAIT_OBJECT_0) {
                    CancelIoEx(pipe, &ov);
                    GetOverlappedResult(pipe, &ov, &w, TRUE);
                    say("[%s] pipe write timed out (game not reading)", id.c_str());
                    return false;
                }
            }
            if (!GetOverlappedResult(pipe, &ov, &w, TRUE) || w == 0) return false;
            done += w;
        }
        return true;
    }

    // Reads the game's HELLO and answers with ours (or a wrong version).
    bool handshake(bool bad_version) {
        PvMsgHeader h;
        std::vector<uint8_t> p;
        if (!read_msg(&h, &p, 10000) || h.type != PV_MSG_HELLO || p.size() < sizeof(PvHello)) {
            say("[%s] no HELLO from the game", id.c_str());
            return false;
        }
        PvHello gh;
        memcpy(&gh, p.data(), sizeof gh);
        gh.game_id[sizeof gh.game_id - 1] = '\0';
        gh.instance_id[sizeof gh.instance_id - 1] = '\0';
        say("[%s] HELLO from game: protocol %u, pid %u, game '%s', instance '%s'", id.c_str(), gh.protocol_version,
            gh.pid, gh.game_id, gh.instance_id);
        check(gh.protocol_version == PV_PROTOCOL_VERSION, "[%s] game speaks protocol %u (host %u)", id.c_str(),
              gh.protocol_version, PV_PROTOCOL_VERSION);
        check(id == gh.instance_id, "[%s] game HELLO echoes the assigned instance id ('%s')", id.c_str(),
              gh.instance_id);
        check(game == gh.game_id, "[%s] game HELLO names catalogue game '%s' ('%s')", id.c_str(), game.c_str(),
              gh.game_id);
        PvHello mine = {};
        mine.protocol_version = bad_version ? PV_PROTOCOL_VERSION + 1 : PV_PROTOCOL_VERSION;
        mine.pid = GetCurrentProcessId();
        snprintf(mine.instance_id, sizeof mine.instance_id, "%s", id.c_str());
        if (gh.protocol_version != PV_PROTOCOL_VERSION && !bad_version) {
            const char* text = "protocol version mismatch";
            std::vector<uint8_t> e(sizeof(PvError) + strlen(text));
            PvError pe = {PV_ERR_VERSION};
            memcpy(e.data(), &pe, sizeof pe);
            memcpy(e.data() + sizeof pe, text, strlen(text));
            send(PV_MSG_ERROR, e.data(), e.size(), PV_FLAG_FATAL);
            return false;
        }
        return send(PV_MSG_HELLO, &mine, sizeof mine);
    }

    void start_reader() {
        reader = std::thread([this] { reader_main(); });
    }

    void reader_main() {
        PvMsgHeader h;
        std::vector<uint8_t> p;
        while (read_msg(&h, &p, INFINITE)) {
            switch (h.type) {
            case PV_MSG_HEARTBEAT:
                if (p.size() >= sizeof(PvHeartbeat)) {
                    PvHeartbeat hb;
                    memcpy(&hb, p.data(), sizeof hb);
                    heartbeat_seq = hb.frame_sequence;
                }
                heartbeats++;
                break;
            case PV_MSG_ERROR: {
                PvError e = {};
                if (p.size() >= sizeof e) memcpy(&e, p.data(), sizeof e);
                std::string text(p.begin() + std::min(p.size(), sizeof e), p.end());
                errors++;
                if (h.flags & PV_FLAG_FATAL) fatal_error = true;
                say("[%s] game ERROR %u%s: %s", id.c_str(), e.code, (h.flags & PV_FLAG_FATAL) ? " (fatal)" : "",
                    text.c_str());
                break;
            }
            case PV_MSG_RUMBLE:
                if (p.size() >= sizeof(PvRumble)) {
                    PvRumble r;
                    memcpy(&r, p.data(), sizeof r);
                    rumbles++;
                    say("[%s] rumble port %u %s", id.c_str(), r.port + 1u, r.on ? "on" : "off");
                }
                break;
            case PV_MSG_DEBUG_RAM_DATA:
                if (p.size() >= sizeof(PvRamData)) {
                    PvRamData d;
                    memcpy(&d, p.data(), sizeof d);
                    std::lock_guard<std::mutex> lock(ack_mutex);
                    auto& v = ram_data[d.request_id];
                    if (d.status == PV_ERR_NONE && p.size() >= sizeof d + d.length)
                        v.assign(p.begin() + sizeof d, p.begin() + sizeof d + d.length);
                    ack_cv.notify_all();
                }
                break;
            case PV_MSG_SAVE_FLUSH_ACK:
                if (p.size() >= sizeof(PvSaveFlushAck)) {
                    PvSaveFlushAck a;
                    memcpy(&a, p.data(), sizeof a);
                    std::lock_guard<std::mutex> lock(ack_mutex);
                    flush_acks[a.request_id] = a.status;
                    ack_cv.notify_all();
                }
                break;
            case PV_MSG_LINK_PACKET: {
                // forward exactly as received, in order, no pacing.
                link_in++;
                std::lock_guard<std::mutex> lock(g_relay_mutex);
                Instance* other = peer.load();
                if (other && other->send(PV_MSG_LINK_PACKET, p.data(), p.size())) other->link_out++;
                break;
            }
            default:
                say("[%s] message 0x%04X (%zu bytes)", id.c_str(), h.type, p.size());
                break;
            }
        }
        closed = true;
    }

    // Returns the sequence of the frame copied into frame_buf (0 on timeout).
    uint64_t wait_frame(uint64_t at_least, DWORD timeout_ms) {
        double deadline = now_ms() + timeout_ms;
        for (;;) {
            uint64_t seq = pv_frame_read(view, frame_buf.data(), frame_buf.size());
            if (seq >= at_least && seq != 0) return seq;
            if (now_ms() > deadline || process_exited()) return 0;
            WaitForSingleObject(frame_event, 50);
        }
    }

    uint64_t current_sequence() const {
        const PvFrameHeader* fh = (const PvFrameHeader*)view;
        return (fh && fh->magic == PV_FRAME_MAGIC) ? fh->sequence : 0;
    }

    const PvFrameHeader* header() const { return (const PvFrameHeader*)view; }

    bool process_exited() const { return pi.hProcess && WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0; }

    bool save_flush(uint32_t req, DWORD timeout_ms, uint32_t* status) {
        PvSaveFlush f = {req};
        if (!send(PV_MSG_SAVE_FLUSH, &f, sizeof f)) return false;
        std::unique_lock<std::mutex> lock(ack_mutex);
        bool got = ack_cv.wait_for(lock, std::chrono::milliseconds(timeout_ms), [&] { return flush_acks.count(req) > 0; });
        if (got) *status = flush_acks[req];
        return got;
    }

    // PV_MSG_DEBUG_RAM_READ; false on timeout or refusal.
    bool ram_read(uint32_t req, uint32_t region, uint32_t address, uint32_t length, std::vector<uint8_t>* out) {
        PvRamRead r = {req, region, address, length};
        if (!send(PV_MSG_DEBUG_RAM_READ, &r, sizeof r)) return false;
        std::unique_lock<std::mutex> lock(ack_mutex);
        if (!ack_cv.wait_for(lock, std::chrono::milliseconds(3000), [&] { return ram_data.count(req) > 0; }))
            return false;
        *out = ram_data[req];
        return out->size() == length;
    }

    // SAVE_FLUSH was already done by the caller; EXIT and time the shutdown.
    void exit_and_check(DWORD timeout_ms) {
        double t0 = now_ms();
        send(PV_MSG_EXIT, NULL, 0);
        DWORD w = WaitForSingleObject(pi.hProcess, timeout_ms);
        double dt = now_ms() - t0;
        DWORD code = 0;
        if (w != WAIT_OBJECT_0) {
            TerminateProcess(pi.hProcess, 99);
            check(false, "[%s] did not exit within %lu ms after EXIT (killed)", id.c_str(), (unsigned long)timeout_ms);
            return;
        }
        GetExitCodeProcess(pi.hProcess, &code);
        check(code == PV_EXIT_OK, "[%s] exited with code %lu, %.0f ms after EXIT (limit %lu ms)", id.c_str(),
              (unsigned long)code, dt, (unsigned long)timeout_ms);
    }

    // Ends the reader thread (it may be relaying into the peer).
    void stop_reader() {
        if (stop_event) SetEvent(stop_event);
        if (pipe != INVALID_HANDLE_VALUE) CancelIoEx(pipe, NULL);
        if (reader.joinable()) reader.join();
    }

    // Host vanishes: close our end without EXIT. The game must notice and quit.
    void drop_pipe() {
        SetEvent(stop_event);
        CancelIoEx(pipe, NULL);
        if (reader.joinable()) reader.join();
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
        pipe = INVALID_HANDLE_VALUE;
    }

    void close() {
        if (stop_event) SetEvent(stop_event);
        if (pi.hProcess && !process_exited()) TerminateProcess(pi.hProcess, 98);
        if (pipe != INVALID_HANDLE_VALUE) {
            CancelIoEx(pipe, NULL);
        }
        if (reader.joinable()) reader.join();
        if (pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe);
        pipe = INVALID_HANDLE_VALUE;
        if (view) UnmapViewOfFile(view);
        view = NULL;
        for (HANDLE* hp : {&mapping, &frame_event, &read_event, &write_event, &stop_event, &job}) {
            if (*hp) CloseHandle(*hp);
            *hp = NULL;
        }
        if (pi.hProcess) CloseHandle(pi.hProcess);
        if (pi.hThread) CloseHandle(pi.hThread);
        pi = {};
    }
};

// ---------------------------------------------------------------------------
// shared setup
// ---------------------------------------------------------------------------

struct Options {
    std::map<std::string, std::string> kv;
    std::vector<std::string> positional;
    bool has(const char* k) const { return kv.count(k) > 0; }
    std::string get(const char* k, const std::string& def = "") const {
        auto it = kv.find(k);
        return it == kv.end() ? def : it->second;
    }
};

struct OptionSpec {
    std::vector<std::string> flags, values;
};
static const OptionSpec kBootOptions = {
    {"--dump", "--bad-version", "--mute", "--drop-pipe", "--rtc-check", "--crash"},
    {"--frames", "--dump-at", "--expect-hash", "--pads", "--script", "--save", "--rom", "--install", "--install-root",
     "--out", "--volume", "--catalog", "--steps", "--refs"}};
static const OptionSpec kLinkOptions = {
    {"--mute"},
    {"--detach-at", "--install-root", "--out", "--volume", "--catalog"}};

// Unknown options and missing values are usage errors (no silent fallbacks).
static bool parse_options(int argc, char** argv, int first, const OptionSpec& spec, Options* o, std::string* err) {
    auto in = [](const std::vector<std::string>& v, const std::string& a) {
        for (auto& x : v)
            if (x == a) return true;
        return false;
    };
    for (int i = first; i < argc; i++) {
        std::string a = argv[i];
        if (a.rfind("--", 0) != 0) {
            o->positional.push_back(a);
            continue;
        }
        if (in(spec.flags, a)) {
            o->kv[a] = "1";
        } else if (a == "--saves" && &spec == &kLinkOptions) {
            if (i + 2 >= argc || std::string(argv[i + 1]).rfind("--", 0) == 0 ||
                std::string(argv[i + 2]).rfind("--", 0) == 0) {
                *err = "--saves needs two files: --saves A.sav B.sav";
                return false;
            }
            o->kv["--save-a"] = argv[++i];
            o->kv["--save-b"] = argv[++i];
        } else if (in(spec.values, a)) {
            if (i + 1 >= argc || std::string(argv[i + 1]).rfind("--", 0) == 0) {
                *err = a + " needs a value";
                return false;
            }
            o->kv[a] = argv[++i];
        } else {
            *err = "unknown option " + a;
            return false;
        }
    }
    return true;
}

static const fs::path kDefaultAppRoot = L"D:\\games\\poke-vault\\app\\games";
static const fs::path kDefaultRomRoot = L"D:\\games\\poke-vault\\build\\gb\\roms";
static const fs::path kDefaultN64RomRoot = L"D:\\games\\poke-vault\\build\\stadium\\roms";
static const fs::path kDefaultRefs = L"D:\\games\\poke-vault\\build\\stadium\\refs";
static const fs::path kDefaultOutRoot = L"D:\\games\\poke-vault\\build\\pvprobe\\out";
static const fs::path kRefSaves = L"D:\\games\\poke-vault\\build\\reference\\saves";

// Prepares a session like the host would: a working directory under
// %LOCALAPPDATA%\PokeVault\sessions\<instanceId>\ with a copy of the ROM and,
// optionally, a working copy of a save.
static bool prepare_instance(Instance& in, const std::string& game, int n, const Options& o,
                             const std::string& save_src, const fs::path& install_root) {
    fs::path catalog = o.has("--catalog") ? fs::u8path(o.get("--catalog")) : find_catalog();
    CatalogEntry ce;
    if (catalog.empty() || !catalog_lookup(catalog, game, &ce)) {
        say("game '%s' not found in games.json (%ls)", game.c_str(), catalog.c_str());
        return false;
    }
    in.game = game;
    in.n64 = ce.platform == "n64";
    in.id = game + "-" + std::to_string(n);
    in.install_dir = install_root / fs::u8path(game);
    if (o.has("--install")) in.install_dir = fs::u8path(o.get("--install"));
    in.exe = in.install_dir / fs::u8path(ce.exe);
    if (!fs::exists(in.exe)) {
        say("spoke not installed: %ls", in.exe.c_str());
        return false;
    }
    fs::path session = local_app_data() / PV_DATA_DIR_NAME / PV_SESSIONS_DIR_NAME / fs::u8path(in.id);
    std::error_code ec;
    fs::remove_all(session, ec);
    fs::create_directories(session, ec);
    fs::path rom_src = o.has("--rom") ? fs::u8path(o.get("--rom")) : (in.n64 ? kDefaultN64RomRoot : kDefaultRomRoot) / fs::u8path(ce.rom_file);
    in.rom = session / fs::u8path(ce.rom_file);
    if (!fs::copy_file(rom_src, in.rom, fs::copy_options::overwrite_existing, ec)) {
        say("cannot copy ROM %ls: %s", rom_src.c_str(), ec.message().c_str());
        return false;
    }
    in.save = session / fs::u8path(game + ".sav");
    if (!save_src.empty()) {
        if (!fs::copy_file(fs::u8path(save_src), in.save, fs::copy_options::overwrite_existing, ec)) {
            say("cannot copy save %s: %s", save_src.c_str(), ec.message().c_str());
            return false;
        }
    }
    in.log = local_app_data() / PV_DATA_DIR_NAME / PV_LOGS_DIR_NAME / fs::u8path(in.id + ".log");
    return true;
}

static bool start_instance(Instance& in, bool bad_version, const Options& o) {
    if (!in.create_ipc()) return false;
    if (!in.spawn({})) return false;
    if (!in.connect(15000)) return false;
    if (!in.handshake(bad_version)) return false;
    if (bad_version) return true; // the caller reads the game's answer itself
    in.start_reader();
    int volume = o.has("--mute") ? 0 : atoi(o.get("--volume", "40").c_str());
    PvVolume v = {(uint8_t)std::max(0, std::min(100, volume)), (uint8_t)(volume == 0 ? 1 : 0), 0};
    in.send(PV_MSG_VOLUME, &v, sizeof v);
    return true;
}

static void send_script(Instance& in, const std::string& script) {
    std::string s = trim(script);
    in.send(PV_MSG_DEBUG_INPUT_SCRIPT, s.data(), s.size());
    say("[%s] input script sent (%zu entries)", in.id.c_str(), split(s, ',').size());
}

static void dump_frame(Instance& in, const fs::path& out_dir, uint64_t seq, const std::map<uint64_t, uint32_t>& expect) {
    const PvFrameHeader* h = in.header();
    uint32_t hash = frame_hash(in.frame_buf.data(), h->width, h->height);
    char name[96];
    snprintf(name, sizeof name, "%s_%05llu.png", in.id.c_str(), (unsigned long long)seq);
    fs::path p = out_dir / name;
    write_png_bgra(p, in.frame_buf.data(), h->width, h->height, h->stride);
    say("[%s] frame %llu %ux%u hash %08X -> %ls", in.id.c_str(), (unsigned long long)seq, h->width, h->height, hash,
        p.c_str());
    auto it = expect.find(seq);
    if (it != expect.end())
        check(hash == it->second, "[%s] frame %llu hash %08X matches the reference %08X", in.id.c_str(),
              (unsigned long long)seq, hash, it->second);
}

static void runtime_checks(Instance& in, const Snapshot& before_install) {
    std::string detail;
    int eps = network_endpoints(in.pi.dwProcessId, &detail);
    check(eps == 0, "[%s] network endpoints owned by pid %lu: %d%s", in.id.c_str(), (unsigned long)in.pi.dwProcessId,
          eps, detail.c_str());
    int wins = visible_windows(in.pi.dwProcessId);
    check(wins == 0, "[%s] visible windows: %d", in.id.c_str(), wins);
    (void)before_install;
}

static void final_checks(Instance& in, const Snapshot& before, double run_ms) {
    runtime_checks(in, before); // again at the end, after any link traffic (game still running)
    auto diff = snapshot_diff(before, snapshot_dir(in.install_dir));
    check(diff.empty(), "[%s] install folder unchanged (%zu differences)", in.id.c_str(), diff.size());
    for (auto& d : diff) say("    changed: %ls", d.c_str());
    // One per second once the handshake is done; run_ms also covers spawn and connect.
    int expected_hb = (int)(run_ms / 1000.0 * 0.9) - 2;
    check(in.heartbeats >= std::max(1, expected_hb), "[%s] heartbeats: %d in %.1f s", in.id.c_str(),
          in.heartbeats.load(), run_ms / 1000.0);
    check(!in.fatal_error, "[%s] no fatal error from the game", in.id.c_str());
}

// ---------------------------------------------------------------------------
// boot
// ---------------------------------------------------------------------------

static int result() {
    say("%s", g_failures ? "RESULT: FAIL" : "RESULT: PASS");
    return g_failures ? 1 : 0;
}

static void check_bad_version(Instance& in) {
    // Expect PV_MSG_ERROR(PV_ERR_VERSION, fatal) and an exit.
    PvMsgHeader h;
    std::vector<uint8_t> p;
    bool got_error = in.read_msg(&h, &p, 5000) && h.type == PV_MSG_ERROR;
    PvError e = {};
    if (got_error && p.size() >= sizeof e) memcpy(&e, p.data(), sizeof e);
    check(got_error && e.code == PV_ERR_VERSION && (h.flags & PV_FLAG_FATAL),
          "[%s] version mismatch answered with PV_MSG_ERROR(PV_ERR_VERSION, fatal)", in.id.c_str());
    DWORD w = WaitForSingleObject(in.pi.hProcess, 5000);
    DWORD code = 0;
    GetExitCodeProcess(in.pi.hProcess, &code);
    check(w == WAIT_OBJECT_0 && code == PV_EXIT_ERROR, "[%s] game exited after the mismatch with PV_EXIT_ERROR (code %lu)", in.id.c_str(),
          (unsigned long)code);
}

static void check_drop_pipe(Instance& in, DWORD timeout_ms = 5000) {
    double t0 = now_ms();
    in.drop_pipe();
    DWORD w = WaitForSingleObject(in.pi.hProcess, timeout_ms);
    DWORD code = 0;
    GetExitCodeProcess(in.pi.hProcess, &code);
    check(w == WAIT_OBJECT_0 && code == PV_EXIT_HOST_LOST, "[%s] pipe closed by the host: game exited with code %lu (PV_EXIT_HOST_LOST = 3) after %.0f ms",
          in.id.c_str(), (unsigned long)code, now_ms() - t0);
}

// ---------------------------------------------------------------------------
// Nintendo 64 games
// ---------------------------------------------------------------------------
//
// They publish a picture only when it changed, so a run is timed in seconds and
// not in frames. --steps names a text file (- reads the steps from stdin while
// the game runs). One step a line, # starts a comment:
//
//   wait SECONDS
//   hold BUTTONS SECONDS           press, then release
//   down BUTTONS | up BUTTONS      press or release until told otherwise
//   stick X Y SECONDS              -128..127, right and up positive, then centred
//   port N [plug|unplug]           plug in controller N (1-4) and use it for the steps that follow, or unplug it
//   dump NAME                      NAME.png and the small picture NAME.thumb in the output folder
//   compare NAME TOLERANCE [SECONDS [X Y W H]]
//                                  wait until the picture is like NAME.thumb in --refs:
//                                  average difference of a colour value (0-255), of the whole
//                                  picture or of a part of it, counted in points of the 64x48 thumb
//   measure NAME [PICTURES]        start checking the rates: 60 screen updates/s, no hitches,
//                                  picture times; and at least PICTURES/s with none dropped
//   end                            end of the measurement
//   flush                          SAVE_FLUSH; the save must exist
//
// Buttons: A B Z START L R UP DOWN LEFT RIGHT CU CD CL CR, joined with +.

static const uint32_t kN64Width = 960, kN64Height = 720;
static const uintmax_t kN64SaveBytes = 0x20000;
static const uint32_t kThumbWidth = 64, kThumbHeight = 48;
static const DWORD kN64ExitMs = 2000;

static const char* const kN64DefaultSteps = "wait 15\nmeasure start\nwait 20\nend\ndump end\n";

static bool n64_buttons(const std::string& text, uint32_t* out) {
    static const std::map<std::string, uint32_t> names = {
        {"A", PV_PAD_A},       {"B", PV_PAD_B},         {"Z", PV_PAD_Z},         {"START", PV_PAD_START},
        {"L", PV_PAD_L},       {"R", PV_PAD_R},         {"UP", PV_PAD_UP},       {"DOWN", PV_PAD_DOWN},
        {"LEFT", PV_PAD_LEFT}, {"RIGHT", PV_PAD_RIGHT}, {"CU", PV_PAD_C_UP},     {"CD", PV_PAD_C_DOWN},
        {"CL", PV_PAD_C_LEFT}, {"CR", PV_PAD_C_RIGHT}};
    *out = 0;
    for (auto& t : split(text, '+')) {
        auto it = names.find(t);
        if (it == names.end()) return false;
        *out |= it->second;
    }
    return *out != 0;
}

// The picture in 64x48, so that a comparison does not depend on fine detail.
static std::vector<uint8_t> thumbnail(const uint8_t* bgra, uint32_t w, uint32_t h, uint32_t stride) {
    std::vector<uint8_t> out;
    for (uint32_t ty = 0; ty < kThumbHeight; ty++) {
        for (uint32_t tx = 0; tx < kThumbWidth; tx++) {
            const uint32_t x0 = tx * w / kThumbWidth, x1 = (tx + 1) * w / kThumbWidth;
            const uint32_t y0 = ty * h / kThumbHeight, y1 = (ty + 1) * h / kThumbHeight;
            uint32_t sum[3] = {0, 0, 0};
            for (uint32_t y = y0; y < y1; y++)
                for (uint32_t x = x0; x < x1; x++)
                    for (int c = 0; c < 3; c++) sum[c] += bgra[(size_t)y * stride + x * 4 + c];
            for (int c = 0; c < 3; c++) out.push_back((uint8_t)(sum[c] / ((x1 - x0) * (y1 - y0))));
        }
    }
    return out;
}

struct ThumbPart {
    uint32_t x = 0, y = 0, w = kThumbWidth, h = kThumbHeight;
    bool valid() const { return w > 0 && h > 0 && x < kThumbWidth && y < kThumbHeight && w <= kThumbWidth - x && h <= kThumbHeight - y; }
};

static double thumbnail_difference(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, const ThumbPart& part) {
    if (a.size() != kThumbWidth * kThumbHeight * 3 || a.size() != b.size()) return 255.0;
    double sum = 0;
    for (uint32_t y = part.y; y < part.y + part.h; y++)
        for (uint32_t i = (y * kThumbWidth + part.x) * 3; i < (y * kThumbWidth + part.x + part.w) * 3; i++)
            sum += abs((int)a[i] - (int)b[i]);
    return sum / (part.w * part.h * 3.0);
}

// Looks for a visible window of the game ten times a second.
struct WindowWatch {
    std::atomic<bool> stop{false};
    std::atomic<int> samples{0}, seen{0};
    std::thread thread;
    explicit WindowWatch(DWORD pid) {
        thread = std::thread([this, pid] {
            while (!stop) {
                samples++;
                if (visible_windows(pid) > 0) seen++;
                Sleep(100);
            }
        });
    }
    void finish() {
        stop = true;
        if (thread.joinable()) thread.join();
    }
    ~WindowWatch() { finish(); }
};

// The folders Windows itself knows, whatever LOCALAPPDATA says. Only their first
// level and what a game of this kind is known to leave there.
static Snapshot snapshot_user_folders() {
    Snapshot s;
    std::vector<fs::path> roots = {local_app_data()};
    for (const wchar_t* key : {L"Local AppData", L"AppData", L"Personal"}) {
        wchar_t buf[MAX_PATH * 4];
        DWORD size = sizeof buf;
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders", key,
                         RRF_RT_REG_SZ, NULL, buf, &size) == ERROR_SUCCESS)
            roots.push_back(buf);
    }
    std::error_code ec;
    for (auto& root : roots) {
        for (auto& e : fs::directory_iterator(root, ec)) s[e.path().wstring()] = {0, 0};
        for (const wchar_t* name : {L"rt64", L"PokemonStadiumRecomp"}) {
            Snapshot inner = snapshot_dir(root / name);
            s.insert(inner.begin(), inner.end());
        }
    }
    // What the session may touch is checked by itself.
    Snapshot own = snapshot_dir(local_app_data() / PV_DATA_DIR_NAME);
    s.insert(own.begin(), own.end());
    return s;
}

struct N64Run {
    Instance& in;
    const Options& o;
    fs::path out_dir, refs;
    PvPad pads[PV_PAD_PORTS] = {};
    uint32_t port = 0;
    std::string measuring;
    double measure_min = 0;
    uintmax_t measure_from = 0;

    void send_pad() { in.send(PV_MSG_PAD, &pads[port], sizeof(PvPad)); }

    uintmax_t log_size() const {
        std::error_code ec;
        return fs::file_size(in.log, ec);
    }

    // The game must stay alive and answer while the steps wait.
    bool sleep(double seconds) {
        const double until = now_ms() + seconds * 1000.0;
        while (now_ms() < until) {
            if (in.process_exited()) return false;
            Sleep((DWORD)std::max(1.0, std::min(20.0, until - now_ms())));
        }
        return !in.process_exited();
    }

    bool picture(std::vector<uint8_t>* thumb) {
        if (pv_frame_read(in.view, in.frame_buf.data(), in.frame_buf.size()) == 0) return false;
        const PvFrameHeader* h = in.header();
        if (thumb) *thumb = thumbnail(in.frame_buf.data(), h->width, h->height, h->stride);
        return true;
    }

    void dump(const std::string& name) {
        std::vector<uint8_t> thumb;
        if (!picture(&thumb)) {
            check(false, "[%s] no picture to dump as %s", in.id.c_str(), name.c_str());
            return;
        }
        const PvFrameHeader* h = in.header();
        const fs::path png = out_dir / fs::u8path(name + ".png");
        write_png_bgra(png, in.frame_buf.data(), h->width, h->height, h->stride);
        std::ofstream(out_dir / fs::u8path(name + ".thumb"), std::ios::binary)
            .write((const char*)thumb.data(), (std::streamsize)thumb.size());
        say("[%s] picture %llu -> %ls", in.id.c_str(), (unsigned long long)in.current_sequence(), png.c_str());
    }

    bool compare(const std::string& name, double tolerance, double seconds, const ThumbPart& part) {
        const std::vector<uint8_t> want = read_bytes(refs / fs::u8path(name + ".thumb"));
        double best = 255.0;
        const double t0 = now_ms();
        do {
            std::vector<uint8_t> have;
            if (picture(&have)) best = std::min(best, thumbnail_difference(want, have, part));
        } while (best > tolerance && now_ms() - t0 < seconds * 1000.0 && sleep(0.05));
        check(best <= tolerance, "[%s] picture like %s: difference %.1f (limit %.1f), %.1f s%s", in.id.c_str(), name.c_str(),
              best, tolerance, (now_ms() - t0) / 1000.0, want.empty() ? ", no such reference" : "");
        if (best > tolerance) dump(name + "-failed");
        return best <= tolerance;
    }

    // The game writes both lines every 5 s.
    void finish_measurement() {
        const std::vector<uint8_t> log = read_bytes(in.log);
        std::string text(log.begin() + (ptrdiff_t)std::min<uintmax_t>(measure_from, log.size()), log.end());
        int periods = 0, pictures = 0, gaps = 0;
        double fps = 0, dls = 0, published = 0, copy = 0, age = 0, max_gap = 0, skipped = 0, slow = 0, late = 0;
        for (std::string& line : split(text, '\n')) {
            double f = 0, g = 0, d = 0, p = 0, c = 0, c99 = 0, a = 0, a99 = 0;
            int over = 0, s8 = 0, a33 = 0;
            unsigned long long skip = 0;
            if (sscanf(line.c_str(), "[frame-stats] %lf fps, max gap %lf ms, %d over 50 ms; dl %lf/s", &f, &g, &over, &d) == 4) {
                periods++;
                fps += f;
                dls += d;
                gaps += over;
                max_gap = std::max(max_gap, g);
            } else if (sscanf(line.c_str(),
                              "[picture-stats] %lf published/s, %llu skipped; copy and publish avg %lf ms p99 %lf ms, %d "
                              "over 8 ms; age avg %lf ms p99 %lf ms, %d over 33 ms",
                              &p, &skip, &c, &c99, &s8, &a, &a99, &a33) == 8) {
                pictures++;
                published += p;
                skipped += (double)skip;
                copy += c * p;
                age += a * p;
                slow += s8;
                late += a33;
            }
        }
        const char* id = in.id.c_str();
        const char* name = measuring.c_str();
        check(periods >= 2 && periods == pictures, "[%s] %s: %d periods of 5 s in the log", id, name, periods);
        if (periods == 0) return;
        if (published > 0) {
            copy /= published;
            age /= published;
            slow = 100.0 * slow / (published * 5.0);
            late = 100.0 * late / (published * 5.0);
        }
        fps /= periods;
        dls /= periods;
        published /= periods;
        const double minutes = periods * 5.0 / 60.0;
        check(fps >= 59.5 && fps <= 60.6, "[%s] %s: %.2f screen updates/s", id, name, fps);
        check(gaps <= std::max(2.0, 2.0 * minutes), "[%s] %s: %d gaps over 50 ms in %.1f min, longest %.0f ms", id, name, gaps,
              minutes, max_gap);
        // Mostly time of the graphics card: under 2 ms, or two to four times that when it runs at its
        // power-saving clocks. What counts for the player is the age of the picture.
        say("[%s] %s: copy and publish average %.2f ms, %.2f%% over 8 ms", id, name, copy, slow);
        check(late <= 1.0, "[%s] %s: picture age average %.1f ms, %.2f%% over 33 ms", id, name, age, late);
        if (measure_min > 0)
            check(published >= measure_min && fabs(published - dls) <= dls * 0.01,
                  "[%s] %s: %.2f pictures/s published of %.2f drawn, %.0f skipped", id, name, published, dls, skipped);
        else
            say("[%s] %s: %.2f pictures/s published of %.2f drawn, %.0f skipped", id, name, published, dls, skipped);
    }

    // False when the run cannot go on.
    bool step(const std::string& line) {
        std::istringstream words(line.substr(0, line.find('#')));
        std::string verb;
        if (!(words >> verb)) return true;
        std::string a;
        double seconds = 0;
        bool ok = true;
        PvPad& pad = pads[port];
        if (verb == "wait") {
            ok = (bool)(words >> seconds);
            if (ok) return sleep(seconds);
        } else if (verb == "hold") {
            uint32_t buttons = 0;
            ok = words >> a >> seconds && n64_buttons(a, &buttons);
            if (ok) {
                const uint32_t before = pad.buttons;
                pad.buttons |= buttons;
                send_pad();
                const bool alive = sleep(seconds);
                pad.buttons = before;
                send_pad();
                return alive;
            }
        } else if (verb == "down" || verb == "up") {
            uint32_t buttons = 0;
            ok = words >> a && n64_buttons(a, &buttons);
            if (ok) {
                pad.buttons = verb == "down" ? pad.buttons | buttons : pad.buttons & ~buttons;
                send_pad();
            }
        } else if (verb == "stick") {
            int x = 0, y = 0;
            ok = words >> x >> y >> seconds && x >= -128 && x <= 127 && y >= -128 && y <= 127;
            if (ok) {
                pad.axis_x = (int8_t)x;
                pad.axis_y = (int8_t)y;
                send_pad();
                const bool alive = sleep(seconds);
                pad.axis_x = pad.axis_y = 0;
                send_pad();
                return alive;
            }
        } else if (verb == "port") {
            uint32_t n = 0;
            ok = words >> n && n >= 1 && n <= PV_PAD_PORTS;
            if (ok) {
                if (!(words >> a)) a = "plug";
                ok = a == "plug" || a == "unplug";
            }
            if (ok) {
                const uint32_t before = port;
                port = n - 1;
                pads[port] = {};
                pads[port].port = (uint8_t)port;
                pads[port].flags = a == "unplug" ? PV_PAD_UNPLUGGED : 0;
                send_pad();
                if (a == "unplug") port = before;
            }
        } else if (verb == "dump") {
            ok = (bool)(words >> a);
            if (ok) dump(a);
        } else if (verb == "compare") {
            double tolerance = 0;
            ok = (bool)(words >> a >> tolerance);
            if (!(words >> seconds)) seconds = 0;
            ThumbPart part;
            if (words >> part.x) ok = ok && words >> part.y >> part.w >> part.h && part.valid();
            else part = {};
            if (ok) return compare(a, tolerance, seconds, part);
        } else if (verb == "measure") {
            ok = (bool)(words >> a) && measuring.empty();
            if (!(words >> measure_min)) measure_min = 0;
            if (ok) {
                measuring = a;
                measure_from = log_size();
            }
        } else if (verb == "end") {
            ok = !measuring.empty();
            if (ok) finish_measurement();
            measuring.clear();
        } else if (verb == "flush") {
            uint32_t status = 0xFFFFFFFF;
            std::error_code ec;
            const bool acked = in.save_flush(2, 5000, &status);
            check(acked && status == PV_ERR_NONE && fs::file_size(in.save, ec) == kN64SaveBytes,
                  "[%s] SAVE_FLUSH: status %u, the save has %llu bytes", in.id.c_str(), status,
                  (unsigned long long)(fs::exists(in.save, ec) ? fs::file_size(in.save, ec) : 0));
        } else {
            ok = false;
        }
        if (!ok) check(false, "bad step: %s", line.c_str());
        return ok;
    }
};

static int cmd_boot_n64(const Options& o, const std::string& game) {
    for (const char* name : {"--frames", "--dump", "--dump-at", "--expect-hash", "--pads", "--script", "--rtc-check"}) {
        if (o.has(name)) {
            say("%s is for Game Boy games, use --steps", name);
            return 2;
        }
    }
    const fs::path out_dir = o.has("--out") ? fs::u8path(o.get("--out")) : kDefaultOutRoot / fs::u8path("boot-" + game);
    std::error_code ec;
    fs::create_directories(out_dir, ec);
    const std::string steps_file = o.get("--steps");
    std::string steps = kN64DefaultSteps;
    if (o.has("--steps") && steps_file != "-") {
        steps = read_text(fs::u8path(steps_file));
        if (steps.empty()) {
            say("cannot read %s", steps_file.c_str());
            return 2;
        }
    }

    Instance in;
    if (!prepare_instance(in, game, 1, o, o.get("--save"),
                          o.has("--install-root") ? fs::u8path(o.get("--install-root")) : kDefaultAppRoot))
        return 2;
    const Snapshot before = snapshot_dir(in.install_dir), user_before = snapshot_user_folders();
    const double t_start = now_ms();
    if (!start_instance(in, o.has("--bad-version"), o)) return 1;
    WindowWatch windows(in.pi.dwProcessId);
    const auto finish_windows = [&] {
        windows.finish();
        check(windows.seen == 0, "[%s] visible window in %d of %d samples", in.id.c_str(), windows.seen.load(),
              windows.samples.load());
    };
    const auto check_files = [&] {
        Snapshot after = snapshot_user_folders();
        for (Snapshot::iterator it = after.begin(); it != after.end();) {
            const fs::path p = it->first;
            // The save, its folder and the log may change; folders have no time of their own here.
            it = p == in.save || p == in.log ? after.erase(it) : std::next(it);
        }
        Snapshot expected = user_before;
        expected.erase(in.save.wstring());
        expected.erase(in.log.wstring());
        const auto diff = snapshot_diff(expected, after);
        check(diff.empty(), "[%s] user folders unchanged except for the save and the log (%zu differences)", in.id.c_str(),
              diff.size());
        for (auto& d : diff) say("    changed: %ls", d.c_str());
        const auto install = snapshot_diff(before, snapshot_dir(in.install_dir));
        check(install.empty(), "[%s] install folder unchanged (%zu differences)", in.id.c_str(), install.size());
        for (auto& d : install) say("    changed: %ls", d.c_str());
    };
    if (o.has("--bad-version")) {
        check_bad_version(in);
        finish_windows();
        check_files();
        return result();
    }

    if (in.wait_frame(1, 30000) == 0) {
        check(false, "[%s] no picture after 30 s (process %s)", in.id.c_str(), in.process_exited() ? "exited" : "alive");
        return result();
    }
    say("[%s] first picture after %.1f s", in.id.c_str(), (now_ms() - t_start) / 1000.0);
    const PvFrameHeader* h = in.header();
    check(h->width == kN64Width && h->height == kN64Height && h->stride == kN64Width * 4, "[%s] picture %ux%u stride %u",
          in.id.c_str(), h->width, h->height, h->stride);

    N64Run run{in, o, out_dir, o.has("--refs") ? fs::u8path(o.get("--refs")) : kDefaultRefs};
    bool alive = true;
    if (steps_file == "-") {
        std::string line;
        while (alive && std::getline(std::cin, line) && trim(line) != "quit") {
            alive = run.step(line);
            say("> %s", trim(line).c_str());
        }
    } else {
        std::istringstream lines(steps);
        std::string line;
        while (alive && std::getline(lines, line)) alive = run.step(line);
    }
    if (alive) check(run.measuring.empty(), "[%s] every measurement in the steps has an end", in.id.c_str());
    if (in.process_exited()) {
        DWORD code = 0;
        GetExitCodeProcess(in.pi.hProcess, &code);
        check(false, "[%s] the game ended by itself with code 0x%08lX, log %ls", in.id.c_str(), (unsigned long)code,
              in.log.c_str());
        return result();
    }

    if (o.has("--crash")) {
        const double t0 = now_ms();
        HANDLE thread = CreateRemoteThread(in.pi.hProcess, NULL, 0, (LPTHREAD_START_ROUTINE)0, NULL, 0, NULL);
        check(thread != NULL, "[%s] started a thread at address 0 in the game", in.id.c_str());
        const DWORD w = WaitForSingleObject(in.pi.hProcess, kN64ExitMs);
        DWORD code = 0;
        GetExitCodeProcess(in.pi.hProcess, &code);
        check(w == WAIT_OBJECT_0 && code != 0 && code != PV_EXIT_HOST_LOST, "[%s] ended with code 0x%08lX, %.0f ms after the crash",
              in.id.c_str(), (unsigned long)code, now_ms() - t0);
        if (thread) CloseHandle(thread);
        check(read_text(in.log).find("crash 0xC0000005") != std::string::npos, "[%s] the log names the crash", in.id.c_str());
        finish_windows();
        check_files();
        say("[%s] log: %ls", in.id.c_str(), in.log.c_str());
        return result();
    }
    runtime_checks(in, before);
    const int expected_heartbeats = (int)((now_ms() - t_start) / 1000.0 * 0.9) - 2;
    check(in.heartbeats >= std::max(1, expected_heartbeats), "[%s] heartbeats: %d in %.1f s", in.id.c_str(),
          in.heartbeats.load(), (now_ms() - t_start) / 1000.0);
    check(!in.fatal_error && in.errors == 0, "[%s] no error from the game (%d)", in.id.c_str(), in.errors.load());
    if (o.has("--drop-pipe")) {
        check_drop_pipe(in, kN64ExitMs);
    } else {
        uint32_t status = 0xFFFFFFFF;
        const bool acked = in.save_flush(1, 5000, &status);
        check(acked && status == PV_ERR_NONE, "[%s] SAVE_FLUSH acknowledged (status %u)", in.id.c_str(), status);
        in.exit_and_check(kN64ExitMs);
    }
    finish_windows();
    // Nothing to save gives no file.
    const bool saved = fs::exists(in.save, ec);
    check(!saved || fs::file_size(in.save, ec) == kN64SaveBytes, "[%s] save: %s", in.id.c_str(),
          saved ? (std::to_string(fs::file_size(in.save, ec)) + " bytes").c_str() : "none, the game did not save");
    say("[%s] rumble messages: %d", in.id.c_str(), in.rumbles.load());
    check_files();
    say("[%s] log: %ls", in.id.c_str(), in.log.c_str());
    return result();
}

// ---------------------------------------------------------------------------
// Game Boy games
// ---------------------------------------------------------------------------

struct PadEvent {
    uint64_t start, duration;
    uint32_t buttons;
};

static int cmd_boot(const Options& o) {
    if (o.positional.size() != 1) {
        say("usage: pvprobe boot <gameId> [options]");
        return 2;
    }
    std::string game = o.positional[0];
    CatalogEntry entry;
    if (catalog_lookup(o.has("--catalog") ? fs::u8path(o.get("--catalog")) : find_catalog(), game, &entry) &&
        entry.platform == "n64")
        return cmd_boot_n64(o, game);
    for (const char* name : {"--steps", "--refs", "--crash"}) {
        if (o.has(name)) {
            say("%s is for Nintendo 64 games", name);
            return 2;
        }
    }
    const bool rtc_check = o.has("--rtc-check");
    if (rtc_check && (!is_gen2(game) || o.has("--bad-version") || o.has("--drop-pipe"))) {
        say("--rtc-check needs pokegold, pokesilver or pokecrystal, and no --bad-version or --drop-pipe");
        return 2;
    }
    uint64_t frames = strtoull(o.get("--frames", "3000").c_str(), NULL, 10);
    fs::path out_dir = o.has("--out") ? fs::u8path(o.get("--out")) : kDefaultOutRoot / fs::u8path("boot-" + game);
    std::error_code ec;
    fs::create_directories(out_dir, ec);

    std::vector<uint64_t> dumps = parse_frame_list(o.get("--dump-at", ""));
    if (o.has("--dump")) dumps.push_back(frames);
    std::map<uint64_t, uint32_t> expect;
    for (auto& t : split(o.get("--expect-hash", ""), ',')) {
        auto parts = split(t, ':');
        if (parts.size() == 2) {
            uint64_t f = strtoull(parts[0].c_str(), NULL, 10);
            expect[f] = (uint32_t)strtoul(parts[1].c_str(), NULL, 16);
            dumps.push_back(f);
        }
    }
    std::vector<PadEvent> pads;
    for (auto& t : split(o.get("--pads", ""), ',')) {
        auto parts = split(t, ':');
        if (parts.size() == 3)
            pads.push_back({strtoull(parts[0].c_str(), NULL, 10), strtoull(parts[2].c_str(), NULL, 10),
                            pad_from_letters(parts[1])});
    }

    Instance in;
    if (!prepare_instance(in, game, 1, o, o.get("--save"), o.has("--install-root") ? fs::u8path(o.get("--install-root")) : kDefaultAppRoot))
        return 2;
    if (rtc_check && (!seed_rtc(rtc_path(in.save)) || (!o.has("--save") && !seed_gen2_save(game, in.save)))) {
        say("cannot write the seeded clock and save in %ls", in.save.parent_path().c_str());
        return 2;
    }
    Snapshot before = snapshot_dir(in.install_dir);
    bool bad_version = o.has("--bad-version");
    double t_start = now_ms();
    if (!start_instance(in, bad_version, o)) return 1;
    if (bad_version) {
        check_bad_version(in);
        return result();
    }
    if (o.has("--script")) send_script(in, read_text(fs::u8path(o.get("--script"))));

    uint64_t seq = 0, last_logged = 0;
    uint32_t pad_state = 0;
    bool checked_runtime = false;
    std::vector<bool> dumped(dumps.size(), false);
    uint64_t fps_seq0 = 0;
    double fps_t0 = 0;
    while (seq < frames) {
        uint64_t s = in.wait_frame(seq + 1, 5000);
        if (s == 0) {
            check(false, "[%s] frames stopped at %llu (process %s)", in.id.c_str(), (unsigned long long)seq,
                  in.process_exited() ? "exited" : "alive");
            return 1;
        }
        seq = s;
        if (fps_seq0 == 0 && seq >= 300) {
            fps_seq0 = seq;
            fps_t0 = now_ms();
        }
        uint32_t want = 0;
        for (auto& p : pads)
            if (seq >= p.start && seq < p.start + p.duration) want |= p.buttons;
        if (want != pad_state) {
            PvPad pad = {want, 0, 0, 0};
            in.send(PV_MSG_PAD, &pad, sizeof pad);
            pad_state = want;
        }
        for (size_t i = 0; i < dumps.size(); i++) {
            if (!dumped[i] && seq >= dumps[i]) {
                // The reader may land a frame or two late; report what we got.
                dump_frame(in, out_dir, seq, seq == dumps[i] ? expect : std::map<uint64_t, uint32_t>{});
                if (seq != dumps[i]) {
                    say("[%s] (wanted frame %llu)", in.id.c_str(), (unsigned long long)dumps[i]);
                    if (expect.count(dumps[i]))
                        check(false, "[%s] reference frame %llu missed (got %llu); its hash was not compared",
                              in.id.c_str(), (unsigned long long)dumps[i], (unsigned long long)seq);
                }
                dumped[i] = true;
            }
        }
        if (!checked_runtime && seq >= 240) {
            runtime_checks(in, before);
            checked_runtime = true;
        }
        if (seq - last_logged >= 600) {
            say("[%s] frame %llu, heartbeats %d", in.id.c_str(), (unsigned long long)seq, in.heartbeats.load());
            last_logged = seq;
        }
    }
    if (fps_seq0) {
        double fps = (double)(seq - fps_seq0) * 1000.0 / (now_ms() - fps_t0);
        check(fps > 57.0 && fps < 62.5, "[%s] frame rate %.2f fps (native 59.73)", in.id.c_str(), fps);
    }
    const PvFrameHeader* fh = in.header();
    check(fh->width == 160 && fh->height == 144 && fh->stride == 640, "[%s] frame layout %ux%u stride %u",
          in.id.c_str(), fh->width, fh->height, fh->stride);

    if (o.has("--drop-pipe")) {
        double run_ms = now_ms() - t_start;
        final_checks(in, before, run_ms);
        check_drop_pipe(in);
        say("[%s] log: %ls", in.id.c_str(), in.log.c_str());
        return result();
    }

    uint32_t status = 0xFFFFFFFF;
    bool acked = in.save_flush(1, 5000, &status);
    check(acked && status == PV_ERR_NONE, "[%s] SAVE_FLUSH acknowledged (status %u)", in.id.c_str(), status);
    check(fs::exists(in.save) && fs::file_size(in.save, ec) == 0x8000, "[%s] save written to the session copy %ls",
          in.id.c_str(), in.save.c_str());
    if (rtc_check) check_rtc(in.id, rtc_path(in.save));
    double run_ms = now_ms() - t_start;
    final_checks(in, before, run_ms);
    in.exit_and_check(2000);
    // the game may create only its --save and, for carts with a clock, <save stem>.rtc
    // beside it (the ROM copy is ours).
    const fs::path rtc = rtc_path(in.save);
    std::vector<std::string> extra;
    for (auto& e : fs::directory_iterator(in.save.parent_path(), ec))
        if (e.path() != in.save && e.path() != in.rom && e.path() != rtc)
            extra.push_back(e.path().filename().u8string());
    std::string extra_text;
    for (auto& e : extra) extra_text += " " + e;
    check(extra.empty(), "[%s] session folder holds only the ROM copy, the --save file and its .rtc%s", in.id.c_str(),
          extra_text.c_str());
    say("[%s] log: %ls", in.id.c_str(), in.log.c_str());
    say("%s", g_failures ? "RESULT: FAIL" : "RESULT: PASS");
    return g_failures ? 1 : 0;
}

// ---------------------------------------------------------------------------
// link
// ---------------------------------------------------------------------------

static std::string ref_save_name(const std::string& game) {
    if (game == "pokered") return "red_viridian_pc_pokedex.sav";
    if (game == "pokeblue") return "blue_viridian_pc_pokedex.sav";
    if (game == "pokeyellow") return "yellow_viridian_pc_pokedex.sav";
    return "";
}

// An instance as the automated player sees it.
struct InstanceGame : linkplay::Game {
    Instance& in;
    std::atomic<uint32_t> next_request{100};
    explicit InstanceGame(Instance& i) : in(i) {}
    bool read(uint32_t address, uint32_t length, std::vector<uint8_t>* out) override {
        return in.ram_read(next_request++, PV_MEM_BUS, address, length, out);
    }
    void hold(uint32_t buttons) override {
        PvPad pad = {};
        pad.buttons = buttons;
        in.send(PV_MSG_PAD, &pad, sizeof pad);
    }
    uint64_t frame() override { return in.current_sequence(); }
};

// One trade, played by the same player code as tools/link-check, over this
// program's own relay instead of the host's.
static int cmd_link(const Options& o) {
    if (o.positional.size() != 2) {
        say("usage: pvprobe link <gameA> <gameB> [options]");
        return 2;
    }
    const std::string ga = o.positional[0], gb = o.positional[1];
    if (ref_save_name(ga).empty() || ref_save_name(gb).empty()) {
        say("link plays pokered, pokeblue and pokeyellow only");
        return 2;
    }
    const uint64_t detach_at = strtoull(o.get("--detach-at", "0").c_str(), NULL, 10);
    fs::path out_dir = o.has("--out") ? fs::u8path(o.get("--out")) : kDefaultOutRoot / fs::u8path("link-" + ga + "-" + gb);
    std::error_code ec;
    fs::create_directories(out_dir, ec);
    std::string save_a = o.get("--save-a", (kRefSaves / ref_save_name(ga)).u8string());
    std::string save_b = o.get("--save-b", (kRefSaves / ref_save_name(gb)).u8string());
    fs::path install_root = o.has("--install-root") ? fs::u8path(o.get("--install-root")) : kDefaultAppRoot;

    Gen1Save before_a = gen1_read(fs::u8path(save_a)), before_b = gen1_read(fs::u8path(save_b));
    say("[A] %s save %s: player %s, party %s", ga.c_str(), save_a.c_str(), before_a.player.c_str(),
        party_text(before_a).c_str());
    say("[B] %s save %s: player %s, party %s", gb.c_str(), save_b.c_str(), before_b.player.c_str(),
        party_text(before_b).c_str());

    Instance a, b;
    if (!prepare_instance(a, ga, 1, o, save_a, install_root)) return 2;
    if (!prepare_instance(b, gb, ga == gb ? 2 : 1, o, save_b, install_root)) return 2;
    Snapshot snap_a = snapshot_dir(a.install_dir), snap_b = snapshot_dir(b.install_dir);
    InstanceGame game_a(a), game_b(b);
    linkplay::Player player_a(game_a, ga, 1), player_b(game_b, gb, 2);
    linkplay::Player* players[2] = {&player_a, &player_b};
    linkplay::Meeting meeting;
    std::string errors[2];
    std::atomic<int> finished{0};
    std::atomic<bool> detached{false}, failed{false};
    std::thread threads[2];
    // On every exit path: stop the players, unlink the peers and join both readers
    // before either Instance is destroyed, so no thread uses a dead one.
    struct LinkGuard {
        Instance &a, &b;
        linkplay::Player** players;
        linkplay::Meeting& meeting;
        std::thread* threads;
        void stop_players() {
            players[0]->stop();
            players[1]->stop();
            meeting.cancel();
            for (int i = 0; i < 2; i++)
                if (threads[i].joinable()) threads[i].join();
        }
        ~LinkGuard() {
            stop_players();
            a.peer = nullptr;
            b.peer = nullptr;
            a.stop_reader();
            b.stop_reader();
        }
    } guard{a, b, players, meeting, threads};
    double t_start = now_ms();
    if (!start_instance(a, false, o) || !start_instance(b, false, o)) return 1;

    // Both games are attached before any packet is relayed.
    {
        std::lock_guard<std::mutex> lock(g_relay_mutex);
        a.peer = &b;
        b.peer = &a;
        PvLinkAttach ra = {PV_LINK_ROLE_A, {0, 0, 0}}, rb = {PV_LINK_ROLE_B, {0, 0, 0}};
        a.send(PV_MSG_LINK_ATTACH, &ra, sizeof ra);
        b.send(PV_MSG_LINK_ATTACH, &rb, sizeof rb);
    }
    for (int i = 0; i < 2; i++) {
        threads[i] = std::thread([&, i] {
            linkplay::Player& p = *players[i];
            try {
                p.boot();
                p.walk_to_counter();
                meeting.meet(i, {}, 120, "the counter");
                // The cartridge cannot connect when both receptionists call at the very same
                // moment; then both players are sent away and one waits a little longer.
                std::string said;
                for (int tries = 1; !p.talk_at_counter(&said); tries++) {
                    if (tries == 3) throw std::runtime_error("the receptionist did not connect the games (" + said + ")");
                    meeting.meet(i, {}, 120, "the counter");
                    if (i == 1) p.wait_frames(30);
                }
                p.choose_room(false);
                p.sit_down();
                p.wait_for_trade_screen();
                p.trade();
            } catch (const linkplay::Interrupted&) {
            } catch (const std::exception& e) {
                if (!detached) {
                    errors[i] = std::string(e.what()) + "\n" + p.last_screen();
                    failed = true;
                    meeting.cancel();
                }
            }
            finished++;
        });
    }

    bool checked_runtime = false;
    uint64_t last_logged = 0;
    while (finished < 2) {
        Sleep(5);
        const uint64_t sa = a.current_sequence(), sb = b.current_sequence(), both = std::min(sa, sb);
        if (a.process_exited() || b.process_exited()) {
            check(false, "a game ended by itself");
            return 1;
        }
        if (!checked_runtime && both >= 240) {
            runtime_checks(a, snap_a);
            runtime_checks(b, snap_b);
            checked_runtime = true;
        }
        if (both - last_logged >= 600) {
            say("frames A %llu B %llu, link packets A->B %llu, B->A %llu", (unsigned long long)sa,
                (unsigned long long)sb, (unsigned long long)a.link_in.load(), (unsigned long long)b.link_in.load());
            last_logged = both;
        }
        if (failed || (detach_at && both >= detach_at)) break;
    }
    if (detach_at && finished < 2 && !failed) {
        // The game that drives the clock must go on completing its transfers, with
        // 0xFF (no cable). It makes the next one when the cartridge gets there.
        std::vector<uint8_t> status[2], received;
        check(game_a.read(linkplay::kSerialStatus, 1, &status[0]) && game_b.read(linkplay::kSerialStatus, 1, &status[1]),
              "debug RAM read of the serial state");
        check(!status[0].empty() && !status[1].empty() && (status[0][0] == 2) != (status[1][0] == 2),
              "the games were connected and exactly one drove the clock");
        detached = true;
        guard.stop_players();
        const uint64_t fa = a.current_sequence(), fb = b.current_sequence();
        {
            std::lock_guard<std::mutex> lock(g_relay_mutex);
            a.peer = nullptr;
            b.peer = nullptr;
            a.send(PV_MSG_LINK_DETACH, NULL, 0);
            b.send(PV_MSG_LINK_DETACH, NULL, 0);
        }
        const double t0 = now_ms();
        say("LINK_DETACH sent to both at frames %llu / %llu, serial status %02X / %02X", (unsigned long long)fa,
            (unsigned long long)fb, status[0].empty() ? 0 : status[0][0], status[1].empty() ? 0 : status[1][0]);
        linkplay::Player again_a(game_a, ga, 3), again_b(game_b, gb, 4);
        players[0] = &again_a;
        players[1] = &again_b;
        for (int i = 0; i < 2; i++)
            threads[i] = std::thread([&, i] {
                try {
                    players[i]->keep_trying();
                } catch (const std::exception&) {
                }
            });
        for (int i = 0; i < 2; i++) {
            if (status[i].empty() || status[i][0] != 2) continue;
            InstanceGame& g = i == 0 ? game_a : game_b;
            bool seen = false;
            while (!seen && now_ms() - t0 < 120000) {
                Sleep(20);
                std::vector<uint8_t> st;
                if (!g.read(linkplay::kSerialStatus, 1, &st) || !g.read(linkplay::kSerialReceived, 1, &received)) break;
                seen = st[0] != 2 || received[0] == 0xFF;
            }
            check(seen, "[%s] the game that drives the clock saw that the cable is out, after %.1f s", g.in.id.c_str(),
                  (now_ms() - t0) / 1000);
        }
        while (now_ms() - t0 < 3000) Sleep(20);
        guard.stop_players();
        const double s = (now_ms() - t0) / 1000;
        const double ra = (a.current_sequence() - fa) / s, rb = (b.current_sequence() - fb) / s;
        check(ra > 50 && rb > 50, "both games kept running after LINK_DETACH (%.1f and %.1f fps)", ra, rb);
        players[0] = &player_a;
        players[1] = &player_b;
    } else {
        guard.stop_players(); // both have ended, or one has failed
        for (int i = 0; i < 2; i++)
            check(errors[i].empty(), "[%s] played the trade%s%s", (i == 0 ? a : b).id.c_str(), errors[i].empty() ? "" : ": ",
                  errors[i].c_str());
        if (detach_at) check(false, "the trade was over before frame %llu, the cable was never pulled", (unsigned long long)detach_at);
    }
    for (Instance* in : {&a, &b})
        if (in->wait_frame(1, 1000)) dump_frame(*in, out_dir, in->current_sequence(), {});
    say("link packets relayed: A->B %llu (delivered %llu), B->A %llu (delivered %llu)",
        (unsigned long long)a.link_in.load(), (unsigned long long)b.link_out.load(),
        (unsigned long long)b.link_in.load(), (unsigned long long)a.link_out.load());
    check(a.link_in > 0 && b.link_in > 0, "link traffic flowed both ways over the pipes");

    uint32_t st_a = 0xFFFFFFFF, st_b = 0xFFFFFFFF;
    bool ack_a = a.save_flush(1, 5000, &st_a), ack_b = b.save_flush(1, 5000, &st_b);
    check(ack_a && st_a == 0 && ack_b && st_b == 0, "SAVE_FLUSH acknowledged by both (status %u / %u)", st_a, st_b);
    double run_ms = now_ms() - t_start;
    final_checks(a, snap_a, run_ms);
    final_checks(b, snap_b, run_ms);
    a.exit_and_check(2000);
    b.exit_and_check(2000);

    Gen1Save after_a = gen1_read(a.save), after_b = gen1_read(b.save);
    say("[A] after: player %s, party %s", after_a.player.c_str(), party_text(after_a).c_str());
    say("[B] after: player %s, party %s", after_b.player.c_str(), party_text(after_b).c_str());
    check(after_a.valid_size && after_a.checksum_ok, "[%s] session save: Gen 1 main checksum OK", a.id.c_str());
    check(after_b.valid_size && after_b.checksum_ok, "[%s] session save: Gen 1 main checksum OK", b.id.c_str());
    if (!detach_at) {
        auto has_ot = [](const Gen1Save& s, const std::string& ot) {
            for (auto& m : s.party)
                if (m.ot == ot) return true;
            return false;
        };
        check(has_ot(after_a, before_b.player) && has_ot(after_b, before_a.player),
              "trade complete: %s now holds a Pokemon with OT %s, and %s one with OT %s", a.id.c_str(),
              before_b.player.c_str(), b.id.c_str(), before_a.player.c_str());
    }
    say("session saves: %ls, %ls", a.save.c_str(), b.save.c_str());
    say("%s", g_failures ? "RESULT: FAIL" : "RESULT: PASS");
    return g_failures ? 1 : 0;
}

int main(int argc, char** argv) {
    // Inherited by the spokes: a missing DLL or a crash becomes an exit code
    // instead of a loader/WER dialog on the desktop.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    if (argc < 2) {
        printf("pvprobe (protocol %u)\n"
               "  pvprobe boot <gameId> [--frames N] [--dump] [--dump-at F,..] [--expect-hash F:HASH,..]\n"
               "               [--pads F:BUTTONS:DUR,..] [--script FILE] [--save SAV] [--rom ROM]\n"
               "               [--install DIR] [--out DIR] [--volume 0-100|--mute] [--bad-version] [--drop-pipe]\n"
               "               [--rtc-check]\n"
               "  pvprobe boot pokestadium [--steps FILE|-] [--refs DIR] [--crash] [--save SAV] [--rom ROM]\n"
               "               [--install DIR] [--out DIR] [--volume 0-100|--mute] [--bad-version] [--drop-pipe]\n"
               "  pvprobe link <gameA> <gameB> [--saves SAV_A SAV_B] [--detach-at F]\n"
               "               [--install-root DIR] [--out DIR] [--volume 0-100|--mute]\n",
               PV_PROTOCOL_VERSION);
        return 2;
    }
    std::string cmd = argv[1];
    if (cmd != "boot" && cmd != "link") {
        printf("unknown command %s\n", cmd.c_str());
        return 2;
    }
    Options o;
    std::string err;
    if (!parse_options(argc, argv, 2, cmd == "boot" ? kBootOptions : kLinkOptions, &o, &err)) {
        printf("pvprobe %s: %s (run pvprobe without arguments for usage)\n", cmd.c_str(), err.c_str());
        return 2;
    }
    if (cmd == "boot") return cmd_boot(o);
    if (cmd == "link") return cmd_link(o);
    printf("unknown command %s\n", cmd.c_str());
    return 2;
}
