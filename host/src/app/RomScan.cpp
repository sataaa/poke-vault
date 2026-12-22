#include "RomScan.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <set>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "../platform/Sha1.hpp"
#include "../platform/Sha256.hpp"
#include "../platform/Zip.hpp"
#include "RetroArchConfig.hpp"

namespace pv::app {

using platform::path_from_utf8;
using platform::path_utf8;

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string extension(const std::string& name) {
    const size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? std::string() : lower(name.substr(dot));
}

bool candidate_name(const std::string& name) {
    const std::string ext = extension(name);
    if (ext == ".bin") return lower(name).find("bios") != std::string::npos;
    return ext == ".gb" || ext == ".gbc" || ext == ".gba" || ext == ".z64" || ext == ".n64" || ext == ".v64" ||
           ext == ".min" || ext == ".nds" || ext == ".zip" || disc_file(name);
}

std::string trim_line(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}

bool is_hex(const std::string& s) {
    for (char c : s)
        if (!std::isxdigit((unsigned char)c)) return false;
    return !s.empty();
}

// The first bytes of a file (or zip entry) of no known dump's size: enough for every header hint
// (the Pokémon mini's code is at 0x21AC).
constexpr size_t kHeadBytes = 0x4000;

std::string revision(int v) {
    if (v <= 0 || v > 26) return v == 0 ? "" : "version " + std::to_string(v);
    return std::string("Rev ") + (char)('A' + v - 1);
}

std::string join(const std::vector<std::string>& parts) {
    std::string s;
    for (const std::string& p : parts)
        if (!p.empty()) s += (s.empty() ? "" : ", ") + p;
    return s;
}

// The accepted dump with this SHA-1 and size, or null.
const CatalogGame* game_by_rom(const std::vector<CatalogGame>& catalog, const std::string& sha1, uint64_t size) {
    for (const CatalogGame& g : catalog)
        for (const AcceptedRom& a : g.accepted)
            if (a.rom_sha1 == sha1 && (a.rom_size == 0 || a.rom_size == size)) return &g;
    return nullptr;
}

} // namespace

bool ds_firmware_size(uint64_t size) { return size == (128u << 10) || size == (256u << 10) || size == (512u << 10); }

bool ds_firmware_header(const uint8_t* head, size_t size) {
    if (!head || size < 0x20) return false;
    const uint8_t console = head[0x1D];
    // FF: DS, 20: DS Lite, 43: iQue DS, 63: iQue DS Lite (57, the DSi, is not one).
    const bool ds = console == 0xFF || console == 0x20 || console == 0x43 || console == 0x63;
    return head[0x08] == 'M' && head[0x09] == 'A' && head[0x0A] == 'C' && ds && head[0x1E] == 0xFF && head[0x1F] == 0xFF;
}

bool rom_candidate(const fs::path& file, uint64_t size) {
    const std::string name = path_utf8(file.filename());
    if (candidate_name(name)) return true;
    return extension(name) == ".bin" && (size == kGbaBiosSize || size == kDsBios9Size || ds_firmware_size(size));
}

bool plain_disc(const std::string& name) {
    const std::string ext = extension(name);
    return ext == ".iso" || ext == ".gcm";
}

bool read_plain_disc_header(const std::vector<uint8_t>& first, DiscHeader* out) {
    if (first.size() < 8) return false;
    std::string id((const char*)first.data(), 6);
    for (char c : id)
        if (!std::isalnum((unsigned char)c)) return false;
    out->disc_id = id;
    out->revision = first[7];
    return true;
}

bool rom_entry_cacheable(const RomEntry& e) { return e.problem.empty() && (e.disc_id.empty() || e.game_id.empty() || !e.ra_hash.empty()); }

RomEntry entry_shown(const RomEntry& e, bool discs_readable) {
    if (discs_readable || e.bios || !e.ds_file.empty() || !e.problem.empty() || !disc_file(path_utf8(path_from_utf8(e.path).filename()))) return e;
    RomEntry w = e;
    w.game_id.clear();
    w.sha1.clear();
    w.like.clear();
    w.like_detail.clear();
    w.problem = "pending";
    return w;
}

std::vector<RomEntry> entries_shown(const std::vector<RomEntry>& files, bool discs_readable) {
    std::vector<RomEntry> out;
    out.reserve(files.size());
    for (const RomEntry& e : files) out.push_back(entry_shown(e, discs_readable));
    return out;
}

bool disc_file(const std::string& name) {
    const std::string ext = extension(name);
    return ext == ".iso" || ext == ".gcm" || ext == ".rvz" || ext == ".gcz" || ext == ".ciso";
}

bool parse_disc_header(const std::string& text, DiscHeader* out) {
    DiscHeader h;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        const std::string line = trim_line(text.substr(pos, end - pos));
        pos = end + 1;
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        const std::string key = trim_line(line.substr(0, colon)), value = trim_line(line.substr(colon + 1));
        if (key == "Game ID") h.disc_id = value;
        else if (key == "Revision" && !value.empty() && value.size() < 4 && std::isdigit((unsigned char)value[0])) h.revision = std::stoi(value);
    }
    if (h.disc_id.size() != 6) return false;
    for (char c : h.disc_id)
        if (!std::isalnum((unsigned char)c)) return false;
    h.ra_hash = out->ra_hash;
    *out = h;
    return true;
}

std::string parse_ra_hash(const std::string& text) {
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        const std::string line = lower(trim_line(text.substr(pos, end - pos)));
        pos = end + 1;
        if (line.size() == 32 && is_hex(line)) return line;
    }
    return "";
}

std::vector<std::string> zip_names_from_tail(const std::vector<uint8_t>& tail) {
    std::vector<std::string> names;
    // Central directory headers: "PK\1\2", the name's length at +28, the name at +46.
    for (size_t i = 0; i + 46 <= tail.size(); i++) {
        if (tail[i] != 'P' || tail[i + 1] != 'K' || tail[i + 2] != 1 || tail[i + 3] != 2) continue;
        const size_t n = tail[i + 28] | (tail[i + 29] << 8);
        if (n == 0 || i + 46 + n > tail.size()) continue;
        names.emplace_back((const char*)&tail[i + 46], n);
        i += 45 + n;
    }
    return names;
}

namespace {

// The catalogue game whose header hint (for `system`) `said` starts with; the longest hint wins
// (Stadium 2 before Stadium). Hints are matched in upper case.
const CatalogGame* game_by_header(const std::vector<CatalogGame>& catalog, const std::string& system, const std::string& said) {
    const CatalogGame* best = nullptr;
    for (const CatalogGame& g : catalog) {
        if (g.platform != system || g.header.empty()) continue;
        std::string hint = g.header;
        for (char& c : hint) c = (char)std::toupper((unsigned char)c);
        if (said.rfind(hint, 0) == 0 && (!best || hint.size() > best->header.size())) best = &g;
    }
    return best;
}

// Letters and digits only, upper case: "Hey You, Pikachu!" and "HEY YOU PIKACHU" read the same.
std::string letters_of(const std::string& s) {
    std::string out;
    for (char c : s)
        if (std::isalnum((unsigned char)c)) out += (char)std::toupper((unsigned char)c);
    return out;
}

// A known dump that is no game, by the start of its header name (letters and digits only). Its
// hint may hold several starts, split by '|' (the same game under another name elsewhere).
const NotGame* not_game_by_header(const std::vector<NotGame>& not_games, const std::string& system, const std::string& said) {
    const std::string name = letters_of(said);
    for (const NotGame& n : not_games) {
        if (n.system != system || n.header.empty()) continue;
        size_t from = 0;
        for (;;) {
            const size_t bar = n.header.find('|', from);
            const std::string hint = letters_of(n.header.substr(from, bar == std::string::npos ? std::string::npos : bar - from));
            if (!hint.empty() && name.rfind(hint, 0) == 0) return &n;
            if (bar == std::string::npos) break;
            from = bar + 1;
        }
    }
    return nullptr;
}

} // namespace

Resemblance resemble(const uint8_t* rom, size_t size, const std::vector<CatalogGame>& catalog, const std::vector<NotGame>& not_games) {
    Resemblance r;
    auto name = [&](const std::string& system, const std::string& said) {
        if (const CatalogGame* g = game_by_header(catalog, system, said)) r.game_id = g->id;
        else if (const NotGame* n = not_game_by_header(not_games, system, said)) {
            r.not_game = not_game_reason_key(n->reason);
            r.not_game_label = n->label;
        }
    };
    // Nintendo DS: the start of the Nintendo logo at 0xC0, the game code at 0x0C (three letters for
    // the game, one for the region) and the version at 0x1E.
    static constexpr uint8_t ds_logo[4] = {0x24, 0xFF, 0xAE, 0x51};
    if (size >= 0x200 && std::equal(ds_logo, ds_logo + 4, rom + 0xC0)) {
        std::string code;
        for (size_t i = 0x0C; i < 0x10; i++) code += (char)std::toupper(rom[i]);
        name("nds", code.substr(0, 3));
        if (r.game_id.empty()) return r;
        std::string region;
        switch (code[3]) {
        case 'E': region = "USA"; break;
        case 'J': region = "Japan"; break;
        case 'P': region = "Europe"; break;
        case 'O': region = "USA, Europe"; break;
        case 'T': region = "USA, Australia"; break;
        case 'D': region = "Germany"; break;
        case 'F': region = "France"; break;
        case 'I': region = "Italy"; break;
        case 'S': region = "Spain"; break;
        case 'K': region = "Korea"; break;
        default: break;
        }
        r.detail = join({region, rom[0x1E] > 0 ? "Rev " + std::to_string(rom[0x1E]) : std::string()});
        return r;
    }
    // Game Boy: the Nintendo logo at 0x104, the title at 0x134.
    static constexpr uint8_t logo[4] = {0xCE, 0xED, 0x66, 0x66};
    if (size >= 0x150 && std::equal(logo, logo + 4, rom + 0x104)) {
        std::string title;
        for (size_t i = 0x134; i < 0x144 && rom[i] >= 0x20 && rom[i] < 0x7F; i++) title += (char)std::toupper(rom[i]);
        name("gb", title);
        if (!r.game_id.empty()) r.detail = join({rom[0x14A] == 0 ? "Japan" : "", revision(rom[0x14C])});
        return r;
    }
    // Game Boy Advance: a branch at the start (an ARM instruction ending in 0xEA), the fixed byte
    // 0x96 at 0xB2, the game code at 0xAC (three letters for the
    // game, one for the language) and the version at 0xBC.
    if (size >= 0xC0 && rom[3] == 0xEA && rom[0xB2] == 0x96) {
        std::string code;
        for (size_t i = 0xAC; i < 0xB0; i++) code += (char)std::toupper(rom[i]);
        name("gba", code.substr(0, 3));
        if (r.game_id.empty()) return r;
        std::string language;
        switch (code[3]) {
        case 'E': language = "USA"; break;
        case 'J': language = "Japan"; break;
        case 'P': language = "Europe"; break;
        case 'D': language = "Germany"; break;
        case 'F': language = "France"; break;
        case 'I': language = "Italy"; break;
        case 'S': language = "Spain"; break;
        default: language = std::isalnum((unsigned char)code[3]) ? std::string(1, code[3]) : ""; break; // shown as it is
        }
        r.detail = join({language, rom[0xBC] > 0 ? "Rev " + std::to_string(rom[0xBC]) : std::string()});
        return r;
    }
    // Pokémon mini: "MN" at 0x2100, the game code at 0x21AC (three letters for the game, one for
    // the region).
    if (size >= 0x21C0 && rom[0x2100] == 'M' && rom[0x2101] == 'N') {
        std::string code;
        for (size_t i = 0x21AC; i < 0x21B0; i++) code += (char)std::toupper(rom[i]);
        name("mini", code.substr(0, 3));
        if (!r.game_id.empty()) r.detail = code[3] == 'J' ? "Japan" : "";
        return r;
    }
    // Nintendo 64: the image name at 0x20, the region at 0x3E and the revision at 0x3F, in
    // whichever byte order the dump has.
    if (size < 0x40) return r;
    uint8_t h[0x40];
    std::copy(rom, rom + 0x40, h);
    std::string order;
    if (h[0] == 0x80 && h[1] == 0x37 && h[2] == 0x12 && h[3] == 0x40) {
    } else if (h[0] == 0x37 && h[1] == 0x80 && h[2] == 0x40 && h[3] == 0x12) {
        for (int i = 0; i < 0x40; i += 2) std::swap(h[i], h[i + 1]);
        order = "byte-swapped";
    } else if (h[0] == 0x40 && h[1] == 0x12 && h[2] == 0x37 && h[3] == 0x80) {
        for (int i = 0; i < 0x40; i += 4) std::swap(h[i], h[i + 3]), std::swap(h[i + 1], h[i + 2]);
        order = "byte-swapped";
    } else {
        return r;
    }
    std::string image;
    for (int i = 0x20; i < 0x34; i++) image += (char)std::toupper(h[i]);
    while (!image.empty() && (image.back() == ' ' || image.back() == '\0')) image.pop_back();
    name("n64", image);
    if (r.game_id.empty()) return r;
    std::string region;
    switch (h[0x3E]) {
    case 'E': region = "USA"; break;
    case 'J': region = "Japan"; break;
    case 'P': case 'X': case 'Y': region = "Europe"; break;
    case 'D': region = "Germany"; break;
    case 'F': region = "France"; break;
    case 'I': region = "Italy"; break;
    case 'S': region = "Spain"; break;
    case 'U': region = "Australia"; break;
    default: break;
    }
    r.detail = join({region, revision(h[0x3F]), order});
    return r;
}

NotRecognisedGroup not_recognised_group(const RomEntry& e) {
    if (e.not_game == "voice") return NotRecognisedGroup::NotPlayable;
    if (!e.not_game.empty()) return NotRecognisedGroup::EventCart;
    if (e.problem == "pending") return NotRecognisedGroup::NeedsRuntime;
    if (!e.problem.empty()) return NotRecognisedGroup::CannotRead;
    if (!e.like.empty()) return NotRecognisedGroup::OtherVersion;
    return NotRecognisedGroup::NotSupported;
}

std::vector<NotRecognisedSection> group_not_recognised(const std::vector<RomEntry>& files) {
    std::vector<NotRecognisedSection> out;
    for (NotRecognisedGroup g : {NotRecognisedGroup::OtherVersion, NotRecognisedGroup::NotSupported, NotRecognisedGroup::EventCart,
                                 NotRecognisedGroup::NotPlayable, NotRecognisedGroup::NeedsRuntime, NotRecognisedGroup::CannotRead}) {
        NotRecognisedSection sec{g, {}};
        for (size_t i = 0; i < files.size(); i++)
            if (files[i].not_recognised() && not_recognised_group(files[i]) == g) sec.rows.push_back((int)i);
        if (!sec.rows.empty()) out.push_back(std::move(sec));
    }
    return out;
}

RomEntry identify_rom(const fs::path& file, const std::string& rel, const std::vector<CatalogGame>& catalog,
                      const std::atomic<bool>* cancel, const DiscProbe* probe, const GbaBios* bios,
                      const std::vector<NotGame>* not_games, const DsBios* ds) {
    static const std::vector<NotGame> kNone;
    const std::vector<NotGame>& known = not_games ? *not_games : kNone;
    // A known dump that is no game: by its hash.
    auto not_game = [&](RomEntry& e, const std::string& sha1, uint64_t size) {
        for (const NotGame& n : known)
            if (!n.rom_sha1.empty() && n.rom_sha1 == sha1 && (n.rom_size == 0 || n.rom_size == size)) {
                e.not_game = not_game_reason_key(n.reason);
                e.not_game_label = n.label;
                e.like.clear();
                e.like_detail.clear();
                return true;
            }
        return false;
    };
    auto take = [&](RomEntry& e, const Resemblance& r) {
        e.like = r.game_id;
        e.like_detail = r.detail;
        if (!r.not_game.empty()) {
            e.not_game = r.not_game;
            e.not_game_label = r.not_game_label;
        }
    };
    RomEntry e;
    e.path = rel;
    std::error_code ec;
    e.size = fs::file_size(file, ec);
    if (ec) {
        e.problem = "unreadable";
        return e;
    }
    const std::string name = path_utf8(file.filename());
    if (disc_file(name)) {
        // A GameCube disc: DolphinTool reads its header and its RetroAchievements hash.
        if (!probe || !*probe) {
            e.problem = "pending";
            return e;
        }
        DiscHeader h;
        std::string why;
        if (plain_disc(name)) {
            // An .iso or .gcm: its game ID is read here, DolphinTool only computes its hash.
            std::vector<uint8_t> first;
            if (!platform::read_head(file, 8, &first) || !read_plain_disc_header(first, &h)) {
                PV_LOG("disc %s: no game ID in its first bytes", rel.c_str());
                e.problem = "damaged";
                return e;
            }
        }
        if (!(*probe)(file, &h, &why, cancel)) {
            if (cancel && cancel->load()) {
                e.problem = "cancelled";
                return e;
            }
            PV_LOG("disc %s: %s", rel.c_str(), why.c_str());
            e.problem = "damaged";
            return e;
        }
        e.disc_id = h.disc_id;
        e.disc_revision = h.revision;
        e.ra_hash = h.ra_hash;
        const AcceptedDisc* d = nullptr;
        if (const CatalogGame* g = game_by_disc(catalog, h.disc_id, h.revision, &d)) {
            e.game_id = g->id;
            return e;
        }
        e.like_detail = h.disc_id; // not one of ours: its game ID is all there is to say
        return e;
    }
    auto is_bios = [&](const std::vector<uint8_t>& b) {
        return bios && bios->size != 0 && b.size() == bios->size && platform::sha1_hex(b.data(), b.size()) == bios->sha1;
    };
    // A half of the Nintendo DS BIOS: "bios7" or "bios9", else empty.
    auto ds_bios_half = [&](const std::vector<uint8_t>& b) -> std::string {
        if (!ds) return {};
        for (const auto& [half, dump] : {std::pair<const char*, const BiosDump*>{"bios7", &ds->arm7}, {"bios9", &ds->arm9}})
            if (dump->known() && b.size() == dump->size && platform::sha1_hex(b.data(), b.size()) == dump->sha1) return half;
        return {};
    };
    // A Nintendo DS firmware: only a .bin of a firmware's size is looked at for one.
    auto firmware_named = [&](const std::string& n, uint64_t size) { return ds && extension(n) == ".bin" && ds_firmware_size(size); };
    // A .bin looked at only for the DS (no "bios" in its name, not the Game Boy Advance BIOS's size):
    // a DS BIOS half or firmware, or no ROM at all.
    auto ds_only = [&](const std::string& n, uint64_t size) {
        return extension(n) == ".bin" && !candidate_name(n) && size != kGbaBiosSize && !(bios && bios->size != 0 && size == bios->size);
    };
    auto as_firmware = [&](RomEntry& out, const std::vector<uint8_t>& b, const std::string& inner) {
        if (!ds_firmware_size(b.size()) || !ds_firmware_header(b.data(), b.size())) return false;
        out.ds_file = "firmware";
        out.inner = inner;
        out.sha1 = platform::sha1_hex(b.data(), b.size());
        out.like.clear();
        out.like_detail.clear();
        out.not_game.clear();
        out.not_game_label.clear();
        return true;
    };
    // Only a file (or a zip entry) of a size some known dump has is read whole and hashed; any
    // other gets its first bytes looked at, for a hint of what it is.
    auto known_size = [&](uint64_t size) {
        if (bios && bios->size != 0 && size == bios->size) return true;
        if (ds && ((ds->arm7.known() && size == ds->arm7.size) || (ds->arm9.known() && size == ds->arm9.size))) return true;
        for (const CatalogGame& g : catalog)
            for (const AcceptedRom& a : g.accepted)
                if (a.rom_size == size) return true;
        for (const NotGame& n : known)
            if (!n.rom_sha1.empty() && (n.rom_size == 0 || n.rom_size == size)) return true;
        return false;
    };
    const bool zip = lower(path_utf8(file.extension())) == ".zip";
    if (!zip && ds_only(name, e.size)) {
        if (ds && e.size <= (512u << 10)) {
            bool ok = false;
            const std::vector<uint8_t> bytes = platform::read_bytes(file, &ok);
            if (ok && bytes.size() == e.size) {
                if (const std::string half = ds_bios_half(bytes); !half.empty()) {
                    e.ds_file = half;
                    return e;
                }
                if (firmware_named(name, e.size) && as_firmware(e, bytes, {})) return e;
            }
        }
        e.not_rom = true;
        return e;
    }
    if (!zip) {
        if (e.size > kMaxRomFile) {
            e.problem = "too big";
            return e;
        }
        if (!known_size(e.size)) {
            if (firmware_named(name, e.size)) {
                bool ok = false;
                const std::vector<uint8_t> bytes = platform::read_bytes(file, &ok);
                if (ok && bytes.size() == e.size && as_firmware(e, bytes, {})) return e;
            }
            std::vector<uint8_t> head;
            if (!platform::read_head(file, kHeadBytes, &head)) {
                e.problem = "unreadable";
                return e;
            }
            take(e, resemble(head.data(), head.size(), catalog, known));
            return e;
        }
        bool ok = false;
        const std::vector<uint8_t> bytes = platform::read_bytes(file, &ok);
        if (!ok || bytes.size() != e.size) {
            e.problem = "unreadable";
            return e;
        }
        if (cancel && cancel->load()) {
            e.problem = "cancelled";
            return e;
        }
        if (is_bios(bytes)) {
            e.bios = true;
            return e;
        }
        if (const std::string half = ds_bios_half(bytes); !half.empty()) {
            e.ds_file = half;
            return e;
        }
        e.sha1 = platform::sha1_hex(bytes.data(), bytes.size());
        if (const CatalogGame* g = game_by_rom(catalog, e.sha1, bytes.size())) {
            e.game_id = g->id;
            return e;
        }
        const std::string sha1 = e.sha1;
        e.sha1.clear();
        if (firmware_named(name, bytes.size()) && as_firmware(e, bytes, {})) return e;
        if (not_game(e, sha1, bytes.size())) return e;
        take(e, resemble(bytes.data(), bytes.size(), catalog, known));
        return e;
    }
    // A .zip: its directory first (read from the end of the file), then only the entries that may
    // be a dump; the zip itself is never read whole.
    std::vector<platform::ZipEntry> entries;
    if (!platform::zip_entries_file(file, &entries, nullptr)) {
        e.problem = "damaged";
        return e;
    }
    for (const platform::ZipEntry& z : entries)
        if (disc_file(z.name)) {
            e.problem = "zipped disc"; // Dolphin cannot read a disc inside a .zip
            return e;
        }
    // The dump set's own .zip: known by its hash without unpacking it (hashed as it is read, only
    // when it holds an entry of that dump's size).
    std::string zip_sha;
    for (const CatalogGame& g : catalog)
        for (const AcceptedRom& a : g.accepted) {
            if (a.zip_sha256.empty()) continue;
            for (const platform::ZipEntry& z : entries) {
                if (z.size != a.rom_size || !candidate_name(z.name)) continue;
                if (zip_sha.empty()) zip_sha = platform::sha256_file(file);
                if (zip_sha != a.zip_sha256) continue;
                e.game_id = g.id;
                e.inner = z.name;
                e.sha1 = a.rom_sha1;
                return e;
            }
        }
    bool damaged = false, too_big = false;
    for (const platform::ZipEntry& z : entries) {
        const std::string ln = lower(z.name);
        const bool ds_sized = ds && ((ds->arm7.known() && z.size == ds->arm7.size) || (ds->arm9.known() && z.size == ds->arm9.size));
        const bool bios_sized = extension(ln) == ".bin" && ((bios && bios->size != 0 && z.size == bios->size) || ds_sized ||
                                                            firmware_named(ln, z.size));
        if (ln.empty() || ln.back() == '/' || (!candidate_name(ln) && !bios_sized) || extension(ln) == ".zip") continue;
        if (cancel && cancel->load()) {
            e.problem = "cancelled";
            return e;
        }
        if (z.size > kMaxRomFile) {
            too_big = true;
            continue;
        }
        if (ds_only(ln, z.size)) {
            // Looked into only for the DS: a half or a firmware, else skipped as before.
            std::vector<uint8_t> b;
            if (ds && z.size <= (512u << 10) && platform::zip_read_entry(file, z, kMaxRomFile, &b, nullptr, cancel)) {
                if (const std::string half = ds_bios_half(b); !half.empty()) {
                    e.ds_file = half;
                    e.inner = z.name;
                    e.like.clear();
                    e.like_detail.clear();
                    e.not_game.clear();
                    e.not_game_label.clear();
                    return e;
                }
                if (firmware_named(ln, z.size) && as_firmware(e, b, z.name)) return e;
            }
            continue;
        }
        if (!known_size(z.size)) {
            // No dump of that size: its header only, for a hint.
            std::vector<uint8_t> head;
            if (platform::zip_read_head(file, z, kHeadBytes, &head, nullptr)) {
                if (e.like.empty() && e.not_game.empty()) take(e, resemble(head.data(), head.size(), catalog, known));
            } else {
                damaged = true;
            }
            continue;
        }
        std::vector<uint8_t> rom;
        if (!platform::zip_read_entry(file, z, kMaxRomFile, &rom, nullptr, cancel)) {
            if (cancel && cancel->load()) {
                e.problem = "cancelled";
                return e;
            }
            damaged = true;
            continue;
        }
        if (is_bios(rom)) {
            e.bios = true;
            e.inner = z.name;
            e.like.clear();
            e.like_detail.clear();
            return e;
        }
        if (const std::string half = ds_bios_half(rom); !half.empty()) {
            e.ds_file = half;
            e.inner = z.name;
            e.like.clear();
            e.like_detail.clear();
            e.not_game.clear();
            e.not_game_label.clear();
            return e;
        }
        const std::string sha1 = platform::sha1_hex(rom.data(), rom.size());
        if (const CatalogGame* g = game_by_rom(catalog, sha1, rom.size())) {
            e.game_id = g->id;
            e.inner = z.name;
            e.sha1 = sha1;
            e.like.clear();
            e.like_detail.clear();
            return e;
        }
        if (firmware_named(ln, rom.size()) && as_firmware(e, rom, z.name)) return e;
        if (not_game(e, sha1, rom.size())) return e;
        if (e.like.empty() && e.not_game.empty()) take(e, resemble(rom.data(), rom.size(), catalog, known));
    }
    if (damaged && e.like.empty() && e.not_game.empty()) e.problem = "damaged";
    else if (too_big && e.like.empty() && e.not_game.empty()) e.problem = "too big";
    return e;
}

std::vector<InstalledGame> carts_from(const fs::path& folder, const std::vector<RomEntry>& files,
                                      const std::vector<CatalogGame>& catalog, bool folder_missing,
                                      std::vector<std::string>* duplicates) {
    std::vector<const RomEntry*> sorted;
    for (const RomEntry& f : files)
        if (f.recognised()) sorted.push_back(&f);
    std::sort(sorted.begin(), sorted.end(), [](const RomEntry* a, const RomEntry* b) { return a->path < b->path; });
    auto installed = [&](const CatalogGame& c, const RomEntry& f) {
        InstalledGame g;
        g.game = c;
        g.source.file = folder / path_from_utf8(f.path);
        g.source.inner = f.inner;
        g.source.sha1 = f.sha1;
        g.disc_id = f.disc_id;
        g.ra_hash = f.ra_hash;
        g.folder_missing = folder_missing;
        return g;
    };
    std::vector<InstalledGame> out;
    for (const CatalogGame& c : catalog) {
        // One file per game: the first by path, unless a later one has achievements and it has none
        // (Stadium's Rev A beside its first release).
        const RomEntry* pick = nullptr;
        for (const RomEntry* f : sorted) {
            if (f->game_id != c.id) continue;
            if (!pick) pick = f;
            else if (!dump_has_achievements(installed(c, *pick)) && dump_has_achievements(installed(c, *f))) {
                if (duplicates) duplicates->push_back(pick->path);
                pick = f;
            } else if (duplicates) duplicates->push_back(f->path);
        }
        if (pick) out.push_back(installed(c, *pick));
    }
    return out;
}

DsSystemFiles ds_system_files(const fs::path& folder, const std::vector<RomEntry>& files, const DsBios& ds, bool folder_missing) {
    DsSystemFiles out;
    if (folder_missing || folder.empty()) return out;
    std::vector<const RomEntry*> sorted;
    for (const RomEntry& f : files)
        if (!f.ds_file.empty()) sorted.push_back(&f);
    std::sort(sorted.begin(), sorted.end(), [](const RomEntry* a, const RomEntry* b) { return a->path < b->path; });
    for (const RomEntry* f : sorted) {
        std::optional<RomSource>* slot = nullptr;
        std::string* where = nullptr;
        std::string sha1;
        if (f->ds_file == "bios7" && ds.arm7.known()) slot = &out.bios7, where = &out.bios7_path, sha1 = ds.arm7.sha1;
        else if (f->ds_file == "bios9" && ds.arm9.known()) slot = &out.bios9, where = &out.bios9_path, sha1 = ds.arm9.sha1;
        else if (f->ds_file == "firmware" && f->sha1.size() == 40) slot = &out.firmware, where = &out.firmware_path, sha1 = f->sha1;
        if (!slot || *slot) continue;
        *slot = RomSource{folder / path_from_utf8(f->path), f->inner, sha1};
        *where = f->path;
    }
    return out;
}

void remove_ds_files(const fs::path& system_dir) {
    std::error_code ec;
    for (const char* name : {kDsBios7File, kDsBios9File, kDsFirmwareFile}) fs::remove(system_dir / name, ec);
}

DsPlaced place_ds_files(const DsSystemFiles& files, const fs::path& system_dir) {
    DsPlaced out;
    if (!files.native()) {
        remove_ds_files(system_dir);
        return out;
    }
    std::error_code ec;
    fs::create_directories(system_dir, ec);
    auto place = [&](const RomSource& from, const std::string& rel, const char* name) {
        std::vector<uint8_t> bytes;
        std::string err;
        if (!read_rom(from, &bytes, &err) || !platform::write_file_atomic(system_dir / name, bytes.data(), bytes.size(), &err)) {
            // The file by its path in the ROMs folder, not where that folder is.
            const std::string full = path_utf8(from.file);
            for (size_t at = err.find(full); !full.empty() && at != std::string::npos; at = err.find(full, at + rel.size()))
                err.replace(at, full.size(), rel);
            out.why = std::string(name) + " from " + rel + ": " + err;
            return false;
        }
        return true;
    };
    out.placed = place(*files.bios7, files.bios7_path, kDsBios7File) && place(*files.bios9, files.bios9_path, kDsBios9File) &&
                 place(*files.firmware, files.firmware_path, kDsFirmwareFile);
    if (!out.placed) remove_ds_files(system_dir);
    return out;
}

bool read_rom(const RomSource& source, std::vector<uint8_t>* out, std::string* err) {
    out->clear();
    if (source.file.empty()) {
        if (err) *err = "no ROM";
        return false;
    }
    if (source.inner.empty()) {
        std::error_code ec;
        const uint64_t size = fs::file_size(source.file, ec);
        if (ec || size > kMaxRomFile) {
            if (err) *err = ec ? "cannot read " + path_utf8(source.file) : "the file is too big";
            return false;
        }
        bool ok = false;
        *out = platform::read_bytes(source.file, &ok);
        if (!ok) {
            out->clear();
            if (err) *err = "cannot read " + path_utf8(source.file);
            return false;
        }
    } else {
        std::string why;
        if (!platform::zip_read_file(source.file, source.inner, kMaxRomFile, out, &why)) {
            if (err) *err = path_utf8(source.file) + ": " + why;
            return false;
        }
    }
    if (!source.sha1.empty() && platform::sha1_hex(out->data(), out->size()) != source.sha1) {
        out->clear();
        if (err) *err = path_utf8(source.file) + " changed since it was scanned";
        return false;
    }
    return true;
}

RomSource locate_in_zip(RomSource source) {
    std::string ext = path_utf8(source.file.extension());
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    if (!source.inner.empty() || source.sha1.empty() || ext != ".zip") return source;
    std::vector<platform::ZipEntry> entries;
    std::string why;
    if (!platform::zip_entries_file(source.file, &entries, &why)) return source;
    for (const platform::ZipEntry& e : entries) {
        std::vector<uint8_t> bytes;
        if (!platform::zip_read_file(source.file, e.name, kMaxRomFile, &bytes, &why)) continue;
        if (platform::sha1_hex(bytes.data(), bytes.size()) != source.sha1) continue;
        source.inner = e.name;
        break;
    }
    return source;
}

bool stream_rom(const RomSource& source, const std::function<bool(const uint8_t* data, size_t n)>& sink,
                std::string* err) {
    if (source.file.empty()) {
        if (err) *err = "no ROM";
        return false;
    }
    if (source.inner.empty()) {
        std::ifstream f(source.file, std::ios::binary);
        if (!f) {
            if (err) *err = "cannot read " + path_utf8(source.file);
            return false;
        }
        std::vector<uint8_t> buffer(0x100000);
        for (;;) {
            f.read((char*)buffer.data(), (std::streamsize)buffer.size());
            const size_t got = (size_t)f.gcount();
            if (!got || !sink(buffer.data(), got)) return true;
        }
    }
    std::vector<platform::ZipEntry> entries;
    std::string why = "the zip does not hold that file any more";
    if (platform::zip_entries_file(source.file, &entries, &why))
        for (const platform::ZipEntry& e : entries)
            if (e.name == source.inner) {
                if (platform::zip_stream_entry(source.file, e, sink, &why)) return true;
                break;
            }
    if (err) *err = path_utf8(source.file) + ": " + why;
    return false;
}

bool list_rom_files(const fs::path& folder, std::vector<RomFileStamp>* out, const std::atomic<bool>* cancel) {
    out->clear();
    std::error_code ec;
    if (folder.empty() || !fs::is_directory(folder, ec)) return false;
    fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec);
    if (ec) return false;
    for (; it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        if (cancel && cancel->load()) break;
        const fs::directory_entry& d = *it;
        std::error_code e2;
        if (d.is_directory(e2)) {
            if (it.depth() >= kRomFolderDepth) it.disable_recursion_pending();
            continue;
        }
        if (!d.is_regular_file(e2)) continue;
        RomFileStamp s;
        s.size = d.file_size(e2);
        if (e2 || !rom_candidate(d.path(), s.size)) continue;
        s.path = path_utf8(d.path().lexically_relative(folder));
        const auto t = d.last_write_time(e2);
        if (e2) continue;
        s.mtime = std::to_string((long long)t.time_since_epoch().count());
        out->push_back(std::move(s));
        if (out->size() >= 100000) break;
    }
    std::sort(out->begin(), out->end(), [](const RomFileStamp& a, const RomFileStamp& b) { return a.path < b.path; });
    // The folder may have gone while it was listed.
    return fs::is_directory(folder, ec);
}

// --- the worker ---------------------------------------------------------------

RomScanner::RomScanner(std::vector<CatalogGame> catalog, Commit on_commit, double watch_seconds)
    : m_catalog(std::move(catalog)), m_commit(std::move(on_commit)), m_watch(watch_seconds) {
    m_thread = std::thread([this] { run(); });
}

RomScanner::~RomScanner() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
        m_cancel = true;
    }
    m_cv.notify_all();
    if (m_thread.joinable()) m_thread.join();
}

void RomScanner::start(const std::string& folder, std::vector<RomEntry> cached, bool scanned) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_view.folder = folder;
        m_listing.clear();
        for (const RomEntry& e : cached) {
            m_listing.push_back(RomFileStamp{e.path, e.size, e.mtime});
            if (rom_entry_cacheable(e)) m_cache[folder + "|" + e.path + "|" + std::to_string(e.size) + "|" + e.mtime] = e;
        }
        std::sort(m_listing.begin(), m_listing.end(), [](const RomFileStamp& a, const RomFileStamp& b) { return a.path < b.path; });
        // Files the last run could not settle (a disc without its hash, one waiting for DolphinTool,
        // an unreadable file) are looked at again.
        m_retry = std::any_of(cached.begin(), cached.end(), [](const RomEntry& e) { return !rom_entry_cacheable(e); });
        // Discs known from before wait while there is no DolphinTool (they come back with it).
        m_view.files = entries_shown(cached, (bool)m_probe);
        m_known = scanned;
        m_started = true;
        m_kick = true;
        changed();
    }
    m_cv.notify_all();
}

void RomScanner::choose(const std::string& folder) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_pending = folder;
        m_have_pending = true;
        m_cancel = true; // whatever runs now gives way
    }
    m_cv.notify_all();
}

void RomScanner::cancel() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_have_pending) {
        m_have_pending = false;
        changed();
    }
    if (m_view.scanning && m_view.chosen) m_cancel = true;
}

void RomScanner::set_disc_probe(DiscProbe probe) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_probe = std::move(probe);
        m_probe_gen++;
        m_retry = true; // discs that waited for it
        m_kick = true;
    }
    m_cv.notify_all();
}

void RomScanner::set_file_hook(std::function<void(const RomEntry&)> hook) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_file_hook = std::move(hook);
}

void RomScanner::set_not_games(std::vector<NotGame> not_games) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_not_games = std::move(not_games);
}

void RomScanner::set_gba_bios(GbaBios bios) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_bios = std::move(bios);
}

void RomScanner::set_ds_bios(DsBios bios) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_ds_bios = std::move(bios);
}

RomFolderView RomScanner::view() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_view;
}

void RomScanner::run() {
    std::unique_lock<std::mutex> lock(m_mutex);
    while (!m_stop) {
        if (!m_have_pending && !m_kick)
            m_cv.wait_for(lock, std::chrono::duration<double>(m_watch), [&] { return m_stop.load() || m_have_pending || m_kick; });
        m_kick = false;
        if (m_stop) break;
        if (m_have_pending) {
            const std::string folder = m_pending;
            m_have_pending = false;
            m_cancel = false;
            m_view.scanning = true;
            m_view.chosen = true;
            m_view.scan_folder = folder;
            m_view.seen = m_view.total = 0;
            m_view.found.clear();
            changed();
            lock.unlock();
            std::vector<RomFileStamp> files;
            const bool there = list_rom_files(path_from_utf8(folder), &files, &m_cancel);
            bool done = false;
            if (!there) PV_LOG("ROMs folder %s: not there", folder.c_str());
            else if (!m_cancel) done = scan(folder, true, files);
            if (!done) PV_LOG("ROMs folder %s: scan %s", folder.c_str(), m_cancel ? "cancelled, the previous folder stays" : "not finished");
            lock.lock();
            m_cancel = false;
            m_view.scanning = false;
            m_view.chosen = false;
            m_view.found.clear();
            first_look_done();
            changed();
            continue;
        }
        const std::string folder = m_view.folder;
        if (folder.empty()) {
            if (m_started) first_look_done(); // no folder: nothing to look through (once start() said so)
            continue;
        }
        lock.unlock();
        std::vector<RomFileStamp> files;
        const bool there = list_rom_files(path_from_utf8(folder), &files, &m_stop);
        lock.lock();
        if (m_stop || m_have_pending || folder != m_view.folder) continue;
        if (!there) {
            if (!m_view.missing || !m_view.looked) {
                if (!m_view.missing) PV_LOG("ROMs folder %s: not found (its cartridges are greyed)", folder.c_str());
                m_view.missing = true;
                first_look_done();
                changed();
            }
            continue;
        }
        if (m_view.missing) {
            m_view.missing = false;
            changed();
            PV_LOG("ROMs folder %s: back", folder.c_str());
        }
        if (files == m_listing && !m_retry) {
            first_look_done();
            continue;
        }
        m_cancel = false;
        m_view.scanning = true;
        m_view.chosen = false;
        m_view.scan_folder = folder;
        m_view.seen = 0;
        m_view.total = (int)files.size();
        changed();
        lock.unlock();
        scan(folder, false, files);
        lock.lock();
        m_view.scanning = false;
        first_look_done();
        changed();
    }
}

void RomScanner::first_look_done() {
    if (m_view.looked) return;
    m_view.looked = true;
    PV_LOG("ROMs folder: first look done (%s, %zu file(s))", m_view.folder.empty() ? "none chosen" : m_view.missing ? "not there" : "read",
           m_view.files.size());
    changed();
}

bool RomScanner::scan(const std::string& folder, bool chosen, const std::vector<RomFileStamp>& files) {
    std::vector<RomEntry> out;
    bool retry = false, pending = false;
    uint64_t probe_gen = 0;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        probe_gen = m_probe_gen;
    }
    const fs::path root = path_from_utf8(folder);
    const auto started = std::chrono::steady_clock::now();
    int read = 0;
    for (size_t i = 0; i < files.size(); i++) {
        if (m_stop || m_cancel) return false;
        const RomFileStamp& f = files[i];
        const std::string key = folder + "|" + f.path + "|" + std::to_string(f.size) + "|" + f.mtime;
        RomEntry e;
        bool cached = false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            const auto it = m_cache.find(key);
            if (it != m_cache.end()) e = it->second, cached = true;
        }
        if (!cached) {
            DiscProbe probe;
            GbaBios bios;
            DsBios ds;
            std::vector<NotGame> not_games;
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                probe = m_probe;
                bios = m_bios;
                ds = m_ds_bios;
                not_games = m_not_games;
            }
            e = identify_rom(root / path_from_utf8(f.path), f.path, m_catalog, &m_cancel, &probe, &bios, &not_games, &ds);
            if (e.problem == "cancelled") return false;
            e.size = f.size;
            e.mtime = f.mtime;
            read++;
            if (e.problem == "unreadable") retry = true; // perhaps still being copied: look again
            else if (e.problem == "pending") pending = true; // told once DolphinTool is there
            else if (rom_entry_cacheable(e)) {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_cache[key] = e;
            }
            std::function<void(const RomEntry&)> hook;
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                hook = m_file_hook;
            }
            if (hook) hook(e);
        }
        out.push_back(e);
        std::lock_guard<std::mutex> lock(m_mutex);
        m_view.seen = (int)i + 1;
        m_view.total = (int)files.size();
        if (const RomEntry shown = entry_shown(e, (bool)m_probe); chosen && shown.recognised()) m_view.found.push_back(shown);
        changed();
    }
    std::set<std::string> before, after;
    std::vector<std::string> arrived;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_stop || m_cancel) return false;
        const bool same = m_view.folder == folder && m_known; // the first look at a folder brings nothing "new"
        // What was found is kept and stored as it is; the shelf shows discs only while DolphinTool can read them.
        std::vector<RomEntry> shown = entries_shown(out, (bool)m_probe);
        for (const RomEntry& e : m_view.files)
            if (e.recognised()) before.insert(e.game_id);
        for (const RomEntry& e : shown)
            if (e.recognised() && after.insert(e.game_id).second && same && !before.count(e.game_id)) arrived.push_back(e.game_id);
        m_view.folder = folder;
        m_view.files = std::move(shown);
        m_view.missing = false;
        m_listing = files;
        // A probe that came while this scan ran is not lost: discs left waiting are looked at again.
        m_retry = retry || (pending && m_probe_gen != probe_gen);
        m_known = true;
        if (!chosen && !arrived.empty()) {
            m_view.arrived = arrived;
            m_view.arrived_seq++;
        }
        changed();
    }
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    PV_LOG("ROMs folder %s: %zu file(s), %zu game(s), %d read in %.1f s", folder.c_str(), files.size(), after.size(), read, took);
    if (m_commit) m_commit(folder, out);
    return true;
}

} // namespace pv::app
