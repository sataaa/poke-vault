// Plays Pokémon Stadium by a list of steps in a text file, and takes pictures. Used by
// tools/pvprobe, which plays the host's part itself, and tools/link-check, which uses the
// host's own sessions. C++17.
//
// One step a line, # starts a comment. Times are seconds, because the game publishes a
// picture only when it changed:
//
//   wait SECONDS
//   hold BUTTONS SECONDS           press, then release
//   down BUTTONS | up BUTTONS      press or release until told otherwise
//   stick X Y SECONDS              -128..127, right and up positive, then centred
//   port N [plug|unplug]           plug in controller N (1-4) and use it for the steps that follow, or unplug it
//   dump NAME                      NAME.png and the small picture NAME.thumb in the output folder
//   compare NAME TOLERANCE [SECONDS [X Y W H]]
//                                  wait until the picture is like NAME.thumb in the folder of references:
//                                  average difference of a colour value (0-255), of the whole
//                                  picture or of a part of it, counted in points of the 64x48 thumb
//   until NAME TOLERANCE SECONDS [X Y W H] press BUTTONS,BUTTONS... EVERY [GAP]
//                                  like compare, and meanwhile presses the buttons one after another, GAP
//                                  seconds apart (0.5), every EVERY seconds: plays a battle without reading
//                                  memory
//   peek ADDRESS LENGTH            prints console memory (0x80000000 and up)
//   cart PORT OFFSET LENGTH        prints the RAM of the cartridge in a Transfer Pak
//   expect ADDRESS HEX [SECONDS]   waits until console memory holds these bytes
//   saving PORT SECONDS [BUTTONS]  waits until the game is in the middle of saving to that cartridge
//   saved PORT SECONDS [BUTTONS]   waits until the cartridge in this Transfer Pak holds a whole save that is
//                                  not the one of the start, pressing the buttons every three seconds
//   loaded ID [SECONDS]            waits until this part of Stadium is loaded (hex, see StadiumPlayer.hpp)
//   enter PLACE...                 takes Pokémon from the list of a team entry by their place (1 is the first)
//   lead DEX LEVEL                 in the battles that follow this Pokémon of the team fights first
//   play SECONDS [won|over|battle] plays battles until a cup, a gym or a single battle is over: won
//                                  fails when it was lost; over accepts any end; battle ends after the first
//                                  battle, however it went
//   run FILE                       the steps in another file, from the folder of this one
//
// Buttons: A B Z START L R UP DOWN LEFT RIGHT CU CD CL CR, joined with +.
// A program may have steps of its own, see Game::other.
#pragma once

#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "StadiumPlayer.hpp"
#include "pvproto.h"

namespace stadium {

namespace fs = std::filesystem;

// --- pictures

// PNG with stored deflate blocks; no dependencies.
inline uint32_t crc32_update(uint32_t crc, const uint8_t* d, size_t n) {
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

inline void put_be32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back((uint8_t)(x >> 24));
    v.push_back((uint8_t)(x >> 16));
    v.push_back((uint8_t)(x >> 8));
    v.push_back((uint8_t)x);
}

inline void png_chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    put_be32(out, (uint32_t)data.size());
    std::vector<uint8_t> td(type, type + 4);
    td.insert(td.end(), data.begin(), data.end());
    out.insert(out.end(), td.begin(), td.end());
    put_be32(out, crc32_update(0, td.data(), td.size()));
}

inline bool write_png_bgra(const fs::path& path, const uint8_t* bgra, uint32_t w, uint32_t h, uint32_t stride) {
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

constexpr uint32_t kThumbWidth = 64, kThumbHeight = 48;

// A name from a step script (UTF-8) as a path, whatever the code page.
inline fs::path utf8_path(const std::string& s) {
#if defined(__cpp_char8_t)
    return fs::path(std::u8string(s.begin(), s.end()));
#else
    return fs::u8path(s);
#endif
}

// The picture in 64x48, so that a comparison does not depend on fine detail.
inline std::vector<uint8_t> thumbnail(const uint8_t* bgra, uint32_t w, uint32_t h, uint32_t stride) {
    std::vector<uint8_t> out;
    if (w < kThumbWidth || h < kThumbHeight) return out;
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

inline double thumbnail_difference(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, const ThumbPart& part) {
    if (a.size() != kThumbWidth * kThumbHeight * 3 || a.size() != b.size()) return 255.0;
    double sum = 0;
    for (uint32_t y = part.y; y < part.y + part.h; y++)
        for (uint32_t i = (y * kThumbWidth + part.x) * 3; i < (y * kThumbWidth + part.x + part.w) * 3; i++)
            sum += abs((int)a[i] - (int)b[i]);
    return sum / (part.w * part.h * 3.0);
}

inline bool n64_buttons(const std::string& text, uint32_t* out) {
    static const std::map<std::string, uint32_t> names = {
        {"A", PV_PAD_A},       {"B", PV_PAD_B},         {"Z", PV_PAD_Z},         {"START", PV_PAD_START},
        {"L", PV_PAD_L},       {"R", PV_PAD_R},         {"UP", PV_PAD_UP},       {"DOWN", PV_PAD_DOWN},
        {"LEFT", PV_PAD_LEFT}, {"RIGHT", PV_PAD_RIGHT}, {"CU", PV_PAD_C_UP},     {"CD", PV_PAD_C_DOWN},
        {"CL", PV_PAD_C_LEFT}, {"CR", PV_PAD_C_RIGHT}};
    *out = 0;
    std::istringstream parts(text);
    for (std::string t; std::getline(parts, t, '+');) {
        auto it = names.find(t);
        if (it == names.end()) return false;
        *out |= it->second;
    }
    return *out != 0;
}


// --- playing

// The checksum of the main data of a Red, Blue or Yellow save.
inline bool gen1_sum_ok(const std::vector<uint8_t>& d) {
    if (d.size() <= 0x3523) return false;
    uint8_t sum = 0;
    for (size_t i = 0x2598; i <= 0x3522; i++) sum = (uint8_t)(sum + d[i]);
    return (uint8_t)~sum == d[0x3523];
}

struct Picture {
    std::vector<uint8_t> bgra;
    uint32_t width = 0, height = 0, stride = 0;
};

// The running game, as a program reaches it.
struct Game {
    virtual ~Game() = default;
    // Console memory, or the RAM of a cartridge in a Transfer Pak ((port - 1) << 16 | offset).
    virtual bool read(bool cartridge, uint32_t address, uint32_t length, std::vector<uint8_t>* out) = 0;
    virtual void send(const PvPad& pad) = 0;
    virtual bool picture(Picture* out) = 0; // the newest one
    virtual bool alive() = 0;
    virtual void check(bool ok, const std::string& what) = 0;
    virtual void log(const std::string& text) = 0;
    // Steps that only this program has. False: no such step. `ok`: the step was well formed;
    // `go_on`: the run can go on.
    virtual bool other(const std::string& verb, std::istringstream& words, bool* ok, bool* go_on) {
        (void)verb, (void)words, (void)ok, (void)go_on;
        return false;
    }
};

class Steps {
public:
    fs::path out_dir, refs;
    fs::path folder;   // of the steps
    fs::path gen1_rom; // the battle player takes the moves and the type chart from it
    std::map<int, std::vector<uint8_t>> paks_before; // port -> its save at the start

    explicit Steps(Game& game) : g(game) {}

    Player& battles() {
        if (!m_player) {
            Rules rules;
            check(rules.load(read_file(gen1_rom)), "moves and types read from %s", gen1_rom.filename().string().c_str());
            Player::Console c;
            c.read = [this](uint32_t address, uint32_t length, std::vector<uint8_t>* out) { return g.read(false, address, length, out); };
            c.press = [this](uint32_t buttons, double seconds) {
                m_pads[m_port].buttons = buttons;
                send_pad();
                const bool alive = sleep(seconds);
                m_pads[m_port].buttons = 0;
                send_pad();
                return alive;
            };
            c.wait = [this](double seconds) { return sleep(seconds); };
            c.seconds = [] { return now(); };
            c.log = [this](const std::string& text) { g.log(text); };
            c.picture = [this](const std::string& name) { dump(name); };
            m_player = std::make_unique<Player>(std::move(c), std::move(rules));
        }
        return *m_player;
    }

    // The cartridge's RAM, only its bank with the main data.
    std::vector<uint8_t> cart_main(uint32_t cart) {
        std::vector<uint8_t> ram(0x8000), part;
        for (uint32_t at = 0x2000; at < 0x4000; at += PV_DEBUG_RAM_MAX) {
            if (!g.read(true, (cart - 1) << 16 | at, PV_DEBUG_RAM_MAX, &part)) return {};
            std::copy(part.begin(), part.end(), ram.begin() + at);
        }
        return ram;
    }

    // The game must stay alive while the steps wait.
    bool sleep(double seconds) {
        const double until = now() + seconds;
        while (now() < until) {
            if (!g.alive()) return false;
            std::this_thread::sleep_for(std::chrono::duration<double>(std::max(0.001, std::min(0.020, until - now()))));
        }
        return g.alive();
    }

    void dump(const std::string& name) {
        Picture p;
        if (!g.picture(&p)) {
            check(false, "no picture to dump as %s", name.c_str());
            return;
        }
        const fs::path png = out_dir / utf8_path(name + ".png");
        write_png_bgra(png, p.bgra.data(), p.width, p.height, p.stride);
        const std::vector<uint8_t> thumb = thumbnail(p.bgra.data(), p.width, p.height, p.stride);
        std::ofstream(out_dir / utf8_path(name + ".thumb"), std::ios::binary).write((const char*)thumb.data(), (std::streamsize)thumb.size());
        g.log("picture -> " + png.string());
    }

    // All steps of a text. False when the run cannot go on.
    bool run(const std::string& text) {
        std::istringstream lines(text);
        std::string line;
        while (std::getline(lines, line))
            if (!step(line)) return false;
        return true;
    }
    bool run_file(const fs::path& file) {
        const std::vector<uint8_t> bytes = read_file(file);
        check(!bytes.empty(), "steps of %s", file.filename().string().c_str());
        if (bytes.empty()) return false;
        const fs::path before = folder;
        folder = file.parent_path();
        const bool ok = run(std::string(bytes.begin(), bytes.end()));
        folder = before;
        return ok;
    }

    // False when the run cannot go on.
    bool step(const std::string& line) {
        std::istringstream words(line.substr(0, line.find('#')));
        std::string verb;
        if (!(words >> verb)) return true;
        std::string a;
        double seconds = 0;
        bool ok = true;
        PvPad& pad = m_pads[m_port];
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
                const uint32_t before = m_port;
                m_port = n - 1;
                m_pads[m_port] = {};
                m_pads[m_port].port = (uint8_t)m_port;
                m_pads[m_port].flags = a == "unplug" ? PV_PAD_UNPLUGGED : 0;
                send_pad();
                if (a == "unplug") m_port = before;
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
        } else if (verb == "until") {
            double tolerance = 0, every = 0;
            ok = (bool)(words >> a >> tolerance >> seconds);
            ThumbPart part;
            std::string w;
            ok = ok && (bool)(words >> w);
            if (ok && w != "press") {
                part.x = atoi(w.c_str());
                ok = words >> part.y >> part.w >> part.h >> w && w == "press" && part.valid();
            }
            std::string list;
            double gap = 0.5;
            ok = ok && words >> list >> every && every >= 1;
            if (ok && words >> gap) ok = gap >= 0.1 && gap < every;
            std::vector<uint32_t> presses;
            for (size_t at = 0; ok && at <= list.size();) {
                const size_t comma = std::min(list.find(',', at), list.size());
                uint32_t buttons = 0;
                ok = n64_buttons(list.substr(at, comma - at), &buttons);
                presses.push_back(buttons);
                at = comma + 1;
            }
            if (ok) {
                const std::vector<uint8_t> want = read_file(refs / utf8_path(a + ".thumb"));
                double best = 255.0, pressed = -every;
                const double t0 = now();
                // Waits up to `wait` seconds for the picture; false when it is there.
                const auto watch = [&](double wait) {
                    const double w0 = now();
                    do {
                        Picture p;
                        if (g.picture(&p)) best = thumbnail_difference(want, thumbnail(p.bgra.data(), p.width, p.height, p.stride), part);
                        if (best <= tolerance) return false;
                    } while (now() - w0 < wait && sleep(0.05));
                    return now() - w0 >= wait;
                };
                size_t next = 0;
                while (now() - t0 < seconds && watch(next ? gap : std::max(0.05, pressed + every - now()))) {
                    if (next == 0) pressed = now();
                    pad.buttons |= presses[next];
                    send_pad();
                    if (!sleep(0.15)) return false;
                    pad.buttons &= ~presses[next];
                    send_pad();
                    next = (next + 1) % presses.size();
                }
                check(best <= tolerance, "picture like %s while pressing %s: difference %.1f (limit %.1f), %.1f s%s", a.c_str(),
                      list.c_str(), best, tolerance, now() - t0, want.empty() ? ", no such reference" : "");
                if (best > tolerance) dump(a + "-failed");
                return best <= tolerance;
            }
        } else if (verb == "peek" || verb == "cart") {
            std::string at, len;
            uint32_t cart = 0;
            ok = (verb == "peek" || (words >> cart && cart >= 1 && cart <= PV_PAD_PORTS)) && words >> at >> len;
            if (ok) {
                const uint32_t address = (uint32_t)strtoul(at.c_str(), NULL, 0), length = (uint32_t)strtoul(len.c_str(), NULL, 0);
                std::vector<uint8_t> bytes;
                if (!g.read(cart != 0, cart ? (cart - 1) << 16 | address : address, length, &bytes))
                    g.log(trim(line) + ": refused");
                for (size_t i = 0; i < bytes.size(); i += 32) {
                    std::string hex;
                    char buf[16];
                    for (size_t j = i; j < bytes.size() && j < i + 32; j++) {
                        snprintf(buf, sizeof buf, "%s%02X", j % 4 ? "" : " ", bytes[j]);
                        hex += buf;
                    }
                    snprintf(buf, sizeof buf, "%08X", address + (uint32_t)i);
                    g.log(buf + hex);
                }
            }
        } else if (verb == "expect") {
            std::string at, hex;
            ok = words >> at >> hex && hex.size() % 2 == 0;
            if (!(words >> seconds)) seconds = 0;
            if (ok) {
                std::vector<uint8_t> want, have;
                for (size_t i = 0; i + 1 < hex.size(); i += 2) want.push_back((uint8_t)strtoul(hex.substr(i, 2).c_str(), NULL, 16));
                const double t0 = now();
                bool same = false;
                while (!(same = g.read(false, (uint32_t)strtoul(at.c_str(), NULL, 0), (uint32_t)want.size(), &have) && have == want) &&
                       now() - t0 < seconds && sleep(0.05)) {
                }
                check(same, "memory at %s is %s, after %.1f s", at.c_str(), hex.c_str(), now() - t0);
                return same;
            }
        } else if (verb == "saved" || verb == "saving") {
            const bool whole = verb == "saved";
            uint32_t cart = 0, buttons = 0;
            ok = words >> cart >> seconds && paks_before.count((int)cart) && paks_before[(int)cart].size() == 0x8000;
            if (words >> a) ok = ok && n64_buttons(a, &buttons);
            if (ok) {
                const std::vector<uint8_t> start = paks_before[(int)cart];
                const double t0 = now();
                double pressed = t0;
                bool done = false;
                while (!done && now() - t0 < seconds) {
                    if (buttons && now() - pressed > 3) {
                        pad.buttons |= buttons;
                        send_pad();
                        if (!sleep(0.15)) return false;
                        pad.buttons &= ~buttons;
                        send_pad();
                        pressed = now();
                    }
                    if (!sleep(whole ? 0.2 : 0.002)) return false;
                    const std::vector<uint8_t> ram = cart_main(cart);
                    done = !whole ? ram.size() > 0x3523 && !gen1_sum_ok(ram)
                                  : gen1_sum_ok(ram) && !std::equal(ram.begin() + 0x2598, ram.begin() + 0x3523, start.begin() + 0x2598);
                }
                check(done, "port %u: the game %s, after %.1f s", cart, whole ? "saved" : "is saving", now() - t0);
                if (!done) dump("not-saved");
                return done;
            }
        } else if (verb == "loaded") {
            ok = (bool)(words >> a);
            if (!(words >> seconds)) seconds = 0;
            if (ok) {
                const uint32_t id = (uint32_t)strtoul(a.c_str(), NULL, 16);
                const double t0 = now();
                while (battles().fragment(id) == 0 && now() - t0 < seconds && sleep(0.1)) {
                }
                const bool there = battles().fragment(id) != 0;
                check(there, "part %s of the game is loaded, after %.1f s (loaded:%s)", a.c_str(),
                      now() - t0, battles().loaded().c_str());
                if (!there) dump("not-loaded");
                return there;
            }
        } else if (verb == "enter") {
            int place = 0;
            std::string done;
            ok = (bool)(words >> place);
            while (ok) {
                if (place < 1 || !battles().enter(place)) {
                    check(false, "team entry: took%s, then not %d", done.c_str(), place);
                    dump("not-entered");
                    return false;
                }
                done += " " + std::to_string(place);
                if (!(words >> place)) break;
            }
        } else if (verb == "lead") {
            int dex = 0, level = 0;
            ok = words >> dex >> level && dex > 0 && level > 0;
            if (ok) battles().lead(dex, level);
        } else if (verb == "play") {
            ok = (bool)(words >> seconds);
            if (!(words >> a)) a = "won";
            ok = ok && (a == "won" || a == "over" || a == "battle");
            if (ok) {
                Progress end;
                const double t0 = now();
                const bool one = a == "battle", over = battles().play(seconds, &end, one);
                const bool won = one || end.mode == 0 || end.mode >= 9 ? end.won : (end.flags & (kCupWon | kGymWon | kCastleWon)) != 0;
                check(over && (won || a != "won"), "%s: %s, %d battles won and %d lost, %.1f min", trim(line).c_str(),
                      !over ? "not over" : won ? "WON" : "LOST", battles().won(), battles().lost(), (now() - t0) / 60);
                return over && (won || a != "won");
            }
        } else if (verb == "run") {
            ok = (bool)(words >> a);
            if (ok) return run_file(folder / utf8_path(a));
        } else {
            bool go_on = true;
            if (!g.other(verb, words, &ok, &go_on)) ok = false;
            else if (ok) return go_on;
        }
        if (!ok) check(false, "bad step: %s", line.c_str());
        return ok;
    }

private:
    Game& g;
    PvPad m_pads[PV_PAD_PORTS] = {};
    uint32_t m_port = 0;
    std::unique_ptr<Player> m_player;

    static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    static std::vector<uint8_t> read_file(const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        return {std::istreambuf_iterator<char>(f), {}};
    }
    static std::string trim(const std::string& s) {
        const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
        return a == std::string::npos ? "" : s.substr(a, b - a + 1);
    }
    void check(bool ok, const char* format, ...) {
        char buf[600];
        va_list args;
        va_start(args, format);
        vsnprintf(buf, sizeof buf, format, args);
        va_end(args);
        g.check(ok, buf);
    }
    void send_pad() { g.send(m_pads[m_port]); }

    bool compare(const std::string& name, double tolerance, double seconds, const ThumbPart& part) {
        const std::vector<uint8_t> want = read_file(refs / utf8_path(name + ".thumb"));
        double best = 255.0;
        const double t0 = now();
        do {
            Picture p;
            if (g.picture(&p)) best = std::min(best, thumbnail_difference(want, thumbnail(p.bgra.data(), p.width, p.height, p.stride), part));
        } while (best > tolerance && now() - t0 < seconds && sleep(0.05));
        check(best <= tolerance, "picture like %s: difference %.1f (limit %.1f), %.1f s%s", name.c_str(), best, tolerance, now() - t0,
              want.empty() ? ", no such reference" : "");
        if (best > tolerance) dump(name + "-failed");
        return best <= tolerance;
    }
};

} // namespace stadium
