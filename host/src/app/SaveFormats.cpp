#include "SaveFormats.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <map>
#include <mutex>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "Gen2Save.hpp"
#include "Gen3Save.hpp"
#include "Gen45Save.hpp"
#include "N64Stage.hpp"

namespace pv::app {

using platform::path_utf8;

fs::path rtc_companion(const fs::path& save_file) {
    fs::path p = save_file;
    p.replace_extension(".rtc");
    return p;
}

bool LazyFile::exists() const {
    std::error_code ec;
    return fs::is_regular_file(m_path, ec);
}

const FileBytes& LazyFile::get() const {
    if (!m_done) {
        m_done = true;
        m_file.bytes = platform::read_bytes(m_path, &m_file.read);
        m_file.there = m_file.read || exists();
    }
    return m_file;
}

// ---------------------------------------------------------------------------
// formats and the games that have them
// ---------------------------------------------------------------------------

SaveFormat detect_format(const std::vector<uint8_t>& file) {
    std::vector<uint8_t> sram, block;
    if (gen3::split(file, &sram, &block)) {
        switch (gen3::detect(sram)) {
        case gen3::Layout::RubySapphire: return SaveFormat::RubySapphire;
        case gen3::Layout::Emerald: return SaveFormat::Emerald;
        case gen3::Layout::FireRedLeafGreen: return SaveFormat::FireRedLeafGreen;
        case gen3::Layout::None: return SaveFormat::Unknown;
        }
    }
    if (!gen2::split(file, &sram, &block)) return SaveFormat::Unknown;
    // Gen 2 first: its checks are far stronger than Gen 1's single checksum
    // byte, which a Gen 2 save matches by chance once in 256.
    switch (gen2::detect(sram)) {
    case gen2::Layout::GoldSilver: return SaveFormat::GoldSilver;
    case gen2::Layout::Crystal: return SaveFormat::Crystal;
    case gen2::Layout::None: break;
    }
    // A Gen 2 game that was played but never saved leaves scratch bytes that can
    // fit Gen 1's checksum too. A real Gen 1 save has data in this area.
    if (gen2::never_saved(sram)) return SaveFormat::Unknown;
    return gen1::check(sram) == gen1::Check::Ok ? SaveFormat::Gen1 : SaveFormat::Unknown;
}

SaveFormat layout_format(const std::string& layout) {
    static const std::pair<const char*, SaveFormat> kLayouts[] = {
        {"gen1", SaveFormat::Gen1},         {"goldsilver", SaveFormat::GoldSilver},
        {"crystal", SaveFormat::Crystal},   {"stadium", SaveFormat::Stadium}, {"n64flash", SaveFormat::Stadium},
        {"rubysapphire", SaveFormat::RubySapphire}, {"emerald", SaveFormat::Emerald},
        {"fireredleafgreen", SaveFormat::FireRedLeafGreen}, {"gamecube", SaveFormat::GameCube},
        {"battery", SaveFormat::Battery},   {"tcg", SaveFormat::Battery},     {"none", SaveFormat::Unknown},
        // The DS games with a Pokédex: their save is kept as the core writes it; only its Pokédex is read.
        {"diamondpearl", SaveFormat::Battery}, {"platinum", SaveFormat::Battery}, {"heartgoldsoulsilver", SaveFormat::Battery},
        {"blackwhite", SaveFormat::Battery},   {"black2white2", SaveFormat::Battery}};
    for (const auto& [key, format] : kLayouts)
        if (layout == key) return format;
    return SaveFormat::Unknown;
}

namespace {
std::mutex g_layouts_mutex;
std::map<std::string, std::string> g_layouts; // the save layout key, by game id
} // namespace

void use_game_definitions(const std::vector<CatalogGame>& games) {
    std::map<std::string, std::string> layouts;
    for (const CatalogGame& g : games) layouts[g.id] = g.save_layout;
    {
        std::lock_guard<std::mutex> lock(g_layouts_mutex);
        g_layouts = std::move(layouts);
    }
    use_link_cables(games); // and which cable each game takes
}

std::string layout_of_game(const std::string& game_id) {
    std::lock_guard<std::mutex> lock(g_layouts_mutex);
    const auto it = g_layouts.find(game_id);
    return it == g_layouts.end() ? std::string() : it->second;
}

SaveFormat format_for_game(const std::string& game_id) { return layout_format(layout_of_game(game_id)); }

bool own_save_format(SaveFormat f) { return f == SaveFormat::Stadium || f == SaveFormat::GameCube; }

bool has_own_save(const std::string& game_id) { return own_save_format(format_for_game(game_id)); }

bool gen2_clock_format(SaveFormat f) { return f == SaveFormat::GoldSilver || f == SaveFormat::Crystal; }

bool gci_size_ok(size_t size) { return size > 64 && (size - 64) % 0x2000 == 0 && (size - 64) / 0x2000 <= 2043; }

bool gci_blocks_ok(const std::vector<uint8_t>& gci) {
    return gci_size_ok(gci.size()) && gci.size() == 64 + (((size_t)gci[0x38] << 8) | gci[0x39]) * 0x2000;
}

bool is_gen3_format(SaveFormat f) {
    return f == SaveFormat::RubySapphire || f == SaveFormat::Emerald || f == SaveFormat::FireRedLeafGreen;
}

bool gen3_clock_format(SaveFormat f) { return f == SaveFormat::RubySapphire || f == SaveFormat::Emerald; }

bool gen3_has_clock(const std::string& game_id) { return gen3_clock_format(format_for_game(game_id)); }

// ---------------------------------------------------------------------------
// summaries
// ---------------------------------------------------------------------------

SaveSummary summarize_file(const fs::path& p) {
    SaveSummary s;
    std::error_code ec;
    if (p.empty() || !fs::is_regular_file(p, ec) || fs::file_size(p, ec) == 0) return s;
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(p, &ok);
    if (!ok || data.empty()) return s;
    return summarize_bytes(std::move(data));
}

bool tcg_never_saved(const std::vector<uint8_t>& s) {
    // The Trading Card Game formats its RAM on its first start (04 21 05 at the very start); a game
    // saved in it is the diary's copy in the third bank (08 00, then its size and checksum, at
    // 0x5800), which its title menu looks for before offering Continue. Only a blank place there (all
    // 00 or all FF) is read as never saved: anything else may be a save, and stays as it reads.
    if (s.size() != 0x8000 || s[0] != 0x04 || s[1] != 0x21 || s[2] != 0x05) return false;
    const uint8_t first = s[0x5800];
    if (first != 0x00 && first != 0xFF) return false;
    for (size_t i = 0x5800; i < 0x5900; i++)
        if (s[i] != first) return false;
    return true;
}

SaveSummary summarize_bytes(std::vector<uint8_t> data) {
    SaveSummary s;
    if (data.empty()) return s;
    const SaveFormat format = detect_format(data);
    if (std::vector<uint8_t> flash, footer; gen3::split(data, &flash, &footer)) {
        // A Game Boy Advance save: erased flash holds nothing yet.
        if (format == SaveFormat::Unknown && gen3::never_saved(flash)) return s;
        s.has_data = true;
        s.valid = s.gen3 = is_gen3_format(format) && gen3::parse(flash, &s.info);
        return s;
    }
    if (data.size() >= gen45::kSaveSize && gen45::read(data, &s.info.owned) != gen45::Layout::None) {
        s.has_data = s.ds_dex = true;
        return s;
    }
    std::vector<uint8_t> sram, block;
    if (!gen2::split(data, &sram, &block)) sram = std::move(data);
    // Nothing saved yet: blank RAM, or a game that was played but never saved.
    if (format == SaveFormat::Unknown && (gen1::is_blank(sram) || gen2::never_saved(sram) || tcg_never_saved(sram))) return s;
    s.has_data = true;
    switch (format) {
    case SaveFormat::Unknown: break;
    case SaveFormat::Gen1: s.valid = s.gen1 = block.empty() && gen1::parse(sram, &s.info); break; // always 32 KiB
    case SaveFormat::GoldSilver:
    case SaveFormat::Crystal: s.valid = gen2::parse(sram, &s.info); break;
    default: break;
    }
    return s;
}

namespace {

// The Trading Card Game's characters in a name: a letter is two bytes (0x03, then its code), a digit
// or a space one. A byte of none of them shows as "?".
std::string tcg_name(const uint8_t* p, size_t size) {
    std::string out;
    for (size_t i = 0; i < size && p[i] != 0x00; i++) {
        const uint8_t c = p[i];
        if (c >= 0x60 && c <= 0x69) out += (char)('0' + (c - 0x60));
        else if (c == 0x70) out += ' ';
        else if (c == 0x03 && i + 1 < size) {
            static const char kLow[] = "abdefhijklnopqstuvwxyz"; // 0x64.., with g, c, m and r apart
            const uint8_t l = p[++i];
            if (l >= 0x30 && l <= 0x49) out += (char)('A' + (l - 0x30));
            else if (l >= 0x64 && l <= 0x79) out += kLow[l - 0x64];
            else if (l == 0x4A) out += 'g';
            else if (l == 0x4B) out += 'c';
            else if (l == 0x4C) out += 'm';
            else if (l == 0x8E) out += 'r';
            else out += '?';
        } else {
            out += '?';
        }
    }
    return out;
}

// A whole copy of the Trading Card Game's saved game at `at`: 08 00, the byte count and the 16-bit
// sum of the bytes after its 8-byte header.
bool tcg_whole(const std::vector<uint8_t>& s, size_t at) {
    constexpr size_t kBlockSize = 0x100;
    if (s[at] != 0x08 || s[at + 1] != 0x00) return false;
    const size_t count = (size_t)(s[at + 2] | s[at + 3] << 8);
    if (count == 0 || count > kBlockSize - 8) return false;
    uint16_t sum = 0;
    for (size_t i = 0; i < count; i++) sum = (uint16_t)(sum + s[at + 8 + i]);
    return sum == (uint16_t)(s[at + 4] | s[at + 5] << 8);
}

} // namespace

bool read_tcg(const std::vector<uint8_t>& s, SaveSummary* out) {
    // The saved game is in the first bank at 0x1800, its backup copy in the third at 0x5800, each
    // beside the card collection it was saved with (one byte per card, 0x100 and 0x4100).
    constexpr size_t kCards = 228;
    if (s.size() != 0x8000 || s[0] != 0x04 || s[1] != 0x21 || s[2] != 0x05) return false;
    size_t bank = 0;
    if (!tcg_whole(s, 0x1800)) {
        if (!tcg_whole(s, 0x5800)) return false;
        bank = 0x4000;
    }
    const uint8_t* b = &s[bank + 0x1808];
    // The medals, the map, then the play time: 1/60 s, seconds, minutes, hours (16 bits).
    const int medals = b[0], frames = b[2], seconds = b[3], minutes = b[4], hours = b[5] | b[6] << 8;
    if (medals > 8 || frames > 59 || seconds > 59 || minutes > 59 || hours > 999) return false;
    int cards = 0;
    for (size_t id = 1; id <= kCards; id++)
        if (!(s[bank + 0x100 + id] & 0x80)) cards++; // the high bit: never owned
    out->tcg = true;
    out->medals = medals;
    out->cards = cards;
    // The name is kept once, in the first bank, beside the saved game that was not whole: read with
    // the backup copy it is shown only when every character of it is one the game writes.
    out->info.name = tcg_name(&s[0x10], 16);
    if (bank != 0 && (out->info.name.empty() || out->info.name.find('?') != std::string::npos)) out->info.name.clear();
    out->info.hours = hours;
    out->info.minutes = minutes;
    out->info.seconds = seconds;
    return true;
}

SaveSummary summarize_file(const fs::path& p, const std::string& layout) {
    SaveSummary s;
    std::error_code ec;
    if (p.empty() || !fs::is_regular_file(p, ec) || fs::file_size(p, ec) == 0) return s;
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(p, &ok);
    if (!ok || data.empty()) return s;
    return summarize_bytes(std::move(data), layout);
}

namespace {
gen45::Layout ds_layout(const std::string& layout) {
    if (layout == "diamondpearl") return gen45::Layout::DiamondPearl;
    if (layout == "platinum") return gen45::Layout::Platinum;
    if (layout == "heartgoldsoulsilver") return gen45::Layout::HeartGoldSoulSilver;
    if (layout == "blackwhite") return gen45::Layout::BlackWhite;
    if (layout == "black2white2") return gen45::Layout::Black2White2;
    return gen45::Layout::None;
}

bool all_same(const std::vector<uint8_t>& d) {
    return std::all_of(d.begin(), d.end(), [&](uint8_t b) { return b == d.front(); });
}
} // namespace

SaveSummary summarize_bytes(std::vector<uint8_t> data, const std::string& layout) {
    SaveSummary s;
    if (data.empty()) return s;
    const SaveFormat want = layout_format(layout);
    // A Game Boy or Game Boy Advance game of Gen 1 to 3: its own reader, and only for a save of its
    // own format (a Gen 2 save is no Red save).
    if (want == SaveFormat::Gen1 || gen2_clock_format(want) || is_gen3_format(want)) {
        const SaveFormat found = detect_format(data);
        s = summarize_bytes(std::move(data));
        if (found != want || s.ds_dex) {
            const bool had = s.has_data;
            s = SaveSummary{};
            s.has_data = had;
        }
        return s;
    }
    if (const gen45::Layout ds = ds_layout(layout); ds != gen45::Layout::None) {
        gen1::OwnedSet owned;
        if (gen45::read(data, &owned) == ds) {
            s.has_data = s.ds_dex = true;
            s.info.owned = owned;
            s.valid = gen45::read_trainer(data, ds, &s.info);
            return s;
        }
        // A blank cartridge is no save; anything else is one that cannot be read.
        s.has_data = !all_same(data);
        return s;
    }
    if (layout == "tcg") {
        if (tcg_never_saved(data) || all_same(data)) return s;
        s.has_data = true;
        s.valid = read_tcg(data, &s);
        return s;
    }
    // A layout with no reader: only whether anything was saved (the Trading Card Game's RAM formatted
    // but never saved in is no save, as for any game told from its bytes).
    s.has_data = !all_same(data) && !tcg_never_saved(data);
    s.plain = s.has_data;
    s.bytes = data.size();
    return s;
}

// ---------------------------------------------------------------------------
// the steps a copy goes through
// ---------------------------------------------------------------------------

namespace {
// False when the computer cannot tell the local time of `unix_time`.
bool local_time(int64_t unix_time, std::tm* out) {
    const std::time_t t = (std::time_t)unix_time;
    *out = std::tm{};
#ifdef _WIN32
    return localtime_s(out, &t) == 0;
#else
    return localtime_r(&t, out) != nullptr;
#endif
}

// The game runtime keeps a Nintendo 64 game's save as the core's .srm.
bool srm_copy(SaveFormat format, const fs::path& working) {
    std::string ext = path_utf8(working.extension());
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    return format == SaveFormat::Stadium && ext == ".srm";
}

// The game runtime's .srm of a Nintendo 64 game becomes the FlashRAM the library keeps. Anything
// else stays as it is.
void flash_of_srm(SaveFormat format, std::vector<uint8_t>* data) {
    std::vector<uint8_t> flash;
    if (format == SaveFormat::Stadium && data->size() == n64::kSrmSize && n64::flash_from_srm(*data, &flash))
        *data = std::move(flash);
}

// A Gen 3 copy (mGBA's .srm, a set-aside copy or a copy being stored: the 128 KiB flash, with or
// without a clock footer) in the library's form: the flash, then for a game with a clock the
// footer of a clock read `now` (mGBA's clock is the computer's, so it tells when the game last
// saved). False, with the reason, for any other size, a flash still erased, or one with no whole
// copy of the game's save: nothing may be stored then.
bool gen3_library_form(SaveFormat format, const fs::path& working, int64_t now, std::vector<uint8_t>* data,
                       std::string* err) {
    std::vector<uint8_t> flash, footer;
    if (!gen3::split(*data, &flash, &footer)) {
        if (err)
            *err = path_utf8(working) + " has " + std::to_string(data->size()) + " bytes, a Game Boy Advance save has " +
                   std::to_string(gen3::kFlashSize);
        return false;
    }
    if (gen3::never_saved(flash)) {
        if (err) *err = path_utf8(working) + " holds no save: the flash is erased";
        return false;
    }
    if (gen3::detect(flash) == gen3::Layout::None) {
        if (err) *err = path_utf8(working) + " is no whole save: no copy in it has all its sectors and checksums";
        return false;
    }
    *data = std::move(flash);
    std::tm local{};
    if (gen3_clock_format(format) && local_time(now, &local)) {
        const std::vector<uint8_t> clock = gen3::footer_at(now, local);
        data->insert(data->end(), clock.begin(), clock.end());
    } else if (gen3_clock_format(format)) {
        PV_LOG("the local time is unknown: %s is stored without its clock", path_utf8(working).c_str());
    }
    return true;
}

// For a Gen 2 game, the clock from the clock file beside the copy (either form, read at `now`) is
// appended. No clock file, or one that is not a clock: no block. False (and `data` unchanged) only
// when the clock file is there but cannot be read.
bool append_clock(SaveFormat format, const LazyFile& clock, int64_t now, std::vector<uint8_t>* data, std::string* err) {
    if (!gen2_clock_format(format) || data->size() != gen2::kSramSize || !clock.exists()) return true;
    const FileBytes& rtc = clock.get();
    if (!rtc.read) {
        if (err) *err = "cannot read " + path_utf8(clock.path());
        return false;
    }
    std::vector<uint8_t> block;
    if (gen2::block_from_clock_file(rtc.bytes, now, &block)) data->insert(data->end(), block.begin(), block.end());
    else PV_LOG("%s is not a clock file (%zu bytes): the save is kept without its clock", path_utf8(clock.path()).c_str(),
                rtc.bytes.size());
    return true;
}

// A staged Transfer Pak copy of a Gen 2 cartridge holds the 32 KiB of RAM alone: the library's
// own block, as the save has it now, goes back after it byte for byte (none when it has none), and
// no clock is ever made from the session. False, with the reason, when the library's save cannot
// be read or is no Gen 2 save with or without a block: then nothing may be stored from the copy.
// The save is locked from the start of the session until it is stored, recovered or set aside, and
// the library changes no locked save, so the block is the one the session started with unless
// the file was changed outside Poke Vault.
bool keep_library_block(SaveFormat format, bool stage_copy, const LazyFile& library, std::vector<uint8_t>* data,
                        std::string* err) {
    if (!gen2_clock_format(format) || !stage_copy || data->size() != gen2::kSramSize) return true;
    std::vector<uint8_t> sram, block;
    const FileBytes& have = library.get();
    if (!have.read || !gen2::split(have.bytes, &sram, &block)) {
        *err = "the clock of " + path_utf8(library.path()) + " cannot be read (" +
               (have.read ? std::to_string(have.bytes.size()) + " bytes" : "no file") +
               "), so the cartridge's copy is not stored without it";
        PV_LOG("%s", err->c_str());
        return false;
    }
    data->insert(data->end(), block.begin(), block.end());
    return true;
}

// Whether `data` (32 KiB, no clock) is a whole save of a Game Boy game: the checks of its own generation.
bool whole_cartridge(SaveFormat format, const std::vector<uint8_t>& data) {
    if (data.size() != gen1::kSramSize) return false;
    switch (format) {
    case SaveFormat::Gen1: return gen1::check(data) == gen1::Check::Ok;
    case SaveFormat::GoldSilver: return gen2::detect(data) == gen2::Layout::GoldSilver;
    case SaveFormat::Crystal: return gen2::detect(data) == gen2::Layout::Crystal;
    default: return false;
    }
}
} // namespace

bool size_fits(SaveFormat format, const fs::path& file, size_t size, std::string* err) {
    if (is_gen3_format(format)) {
        if (size == gen3::kFlashSize || size == gen3::kFlashSize + gen3::kClockFooterSize) return true;
        if (err)
            *err = path_utf8(file) + " has " + std::to_string(size) + " bytes, a Game Boy Advance save has " +
                   std::to_string(gen3::kFlashSize) + " (and " + std::to_string(gen3::kClockFooterSize) + " for its clock)";
        return false;
    }
    if (format == SaveFormat::GameCube) {
        if (gci_size_ok(size)) return true;
        if (err) *err = path_utf8(file) + " has " + std::to_string(size) + " bytes: no GameCube memory card file";
        return false;
    }
    if (!own_save_format(format) || size == kStadiumSaveSize) return true;
    if (err)
        *err = path_utf8(file) + " has " + std::to_string(size) + " bytes, a save of this game has " +
               std::to_string(kStadiumSaveSize);
    return false;
}

CopyStep library_form(const WorkingCopy& c, std::vector<uint8_t>* data, std::string* why) {
    const bool session = c.purpose == CopyPurpose::SessionEnd;
    const std::string name = path_utf8(c.path);
    // Recovery only: a game the catalogue no longer has. Where its save belongs is not known, so
    // nothing is stored and the copies are set aside. (A session of such a game does not start; a
    // session's copy of one is kept as the game wrote it.)
    if (!session && c.format == SaveFormat::Unknown) {
        *why = "its game is not in the catalogue";
        return CopyStep::Refused;
    }
    const bool srm = srm_copy(c.format, c.path);
    // At the end of a session only: the core's .srm has one size. At the next start a copy of
    // another size is judged by the size of the save itself (a 128 KiB copy is the FlashRAM).
    if (session && srm && data->size() != n64::kSrmSize && !data->empty()) {
        *why = name + " has " + std::to_string(data->size()) + " bytes, the core's save has " + std::to_string(n64::kSrmSize);
        return CopyStep::Refused;
    }
    // At the end of a session only. A copy saved outside the FlashRAM gives nothing to store, so the
    // session never marks it as being stored and the next start never meets it (it would store the
    // FlashRAM it holds, erased).
    if (session && srm && n64::saved_outside_flash(*data)) {
        // Kept from the library: a save there would be lost, as the library keeps the FlashRAM only.
        PV_LOG("warning: save '%s': the game saved outside its FlashRAM (EEPROM, SRAM or Controller Pak), which is not "
               "kept; the library's save is left as it was", c.save_id.c_str());
        return CopyStep::Nothing;
    }
    flash_of_srm(c.format, data);
    if (!size_fits(c.format, c.path, data->size(), why)) return CopyStep::Refused;
    if (c.format == SaveFormat::GameCube && !gci_blocks_ok(*data)) {
        *why = name + ": its block count does not match its length";
        return CopyStep::Refused;
    }
    // A Transfer Pak cartridge only as a whole save of its game. The session knows the port it put
    // the copy in; the next start knows the stage's copy by its path (for a format without checks
    // of its own), and there a Gen 1 copy has to be whole too (at the end of a session one of no
    // port is kept as the game wrote it).
    const bool own_checks = own_save_format(c.format) || is_gen3_format(c.format);
    const bool whole = session ? c.pak_port : (c.format == SaveFormat::Gen1 || (c.stage_copy && !own_checks));
    if (whole && !whole_cartridge(c.format, *data)) {
        *why = name + (data->size() != gen1::kSramSize
                           ? " has " + std::to_string(data->size()) + " bytes instead of " + std::to_string(gen1::kSramSize)
                           : std::string(" is no whole save: its checksum is wrong"));
        return CopyStep::Refused;
    }
    if (data->empty() && path_utf8(c.path.extension()) == ".eep") {
        // PokeMini's EEPROM file, written empty: nothing to store, the library's save stays.
        PV_LOG("save '%s': the core left an empty EEPROM file; the library's save is left as it was", c.save_id.c_str());
        return CopyStep::Nothing;
    }
    if (data->empty()) {
        *why = "the working copy " + name + " is empty";
        return CopyStep::Refused;
    }
    // A stage's cartridge copy: the library's clock block after it (Gen 2), and nothing else at the
    // end of a session. At the next start a Game Boy Advance copy there still goes through its own
    // form below.
    if (c.stage_copy && (session || !is_gen3_format(c.format)))
        return keep_library_block(c.format, c.stage_copy, c.library, data, why) ? CopyStep::Store : CopyStep::Refused;
    if (is_gen3_format(c.format)) {
        // The core writes its whole flash at the end, erased when the game never saved: with no save
        // yet that is nothing to store. Over a save it is never stored.
        std::vector<uint8_t> flash, footer;
        if (gen3::split(*data, &flash, &footer) && gen3::never_saved(flash) && !c.library.exists()) {
            *data = std::move(flash);
            *why = "still empty after the session";
            return CopyStep::Nothing;
        }
        return gen3_library_form(c.format, c.path, c.now, data, why) ? CopyStep::Store : CopyStep::Refused;
    }
    // At the end of a session only: the clock file beside a Gen 2 copy goes into the save. The next
    // start stores the copy as it is, without reading a clock file.
    if (session && !append_clock(c.format, c.clock, c.now, data, why)) return CopyStep::Refused;
    return CopyStep::Store;
}

bool nothing_new(const WorkingCopy& c, const std::vector<uint8_t>& data, std::string* why) {
    // A Transfer Pak cartridge is stored only when Stadium changed more than what it writes on
    // every boot, a Nintendo 64 game's own save only when it changed at all: a look at the
    // game makes no new version.
    // A Game Boy Advance save likewise, by its flash: the clock after it is new every time.
    if (is_gen3_format(c.format)) {
        const FileBytes& before = c.library.get();
        std::vector<uint8_t> a, b, fa, fb;
        if (before.read && gen3::split(before.bytes, &a, &fa) && gen3::split(data, &b, &fb) && a == b) {
            *why = "unchanged by the session";
            return true;
        }
        // The core writes its whole flash at the end, erased (all 0xFF) when the game never saved.
        if (!before.read && gen3::split(data, &b, &fb) && gen3::never_saved(b)) {
            *why = "still empty after the session";
            return true;
        }
    }
    if (c.pak_port || own_save_format(c.format)) {
        const FileBytes& before = c.library.get();
        if (before.read && (c.pak_port ? !n64::cart_changed(before.bytes, data) : before.bytes == data)) {
            *why = "unchanged by the session";
            return true;
        }
        // No save yet, and the game never wrote one: its FlashRAM is still erased.
        if (!before.read && !c.pak_port && std::all_of(data.begin(), data.end(), [](uint8_t b) { return b == 0xFF; })) {
            *why = "still empty after the session";
            return true;
        }
    }
    return false;
}

bool set_aside_form(SaveFormat format, const fs::path& copy, int64_t now, std::vector<uint8_t>* data, std::string* err,
                    std::string* clock_note) {
    if (is_gen3_format(format)) return gen3_library_form(format, copy, now, data, err);
    const LazyFile clock(rtc_companion(copy));
    if (std::string why; !append_clock(format, clock, now, data, &why)) *clock_note = why;
    return true;
}

AsideForm aside_form(SaveFormat format, const std::string& game_id, const fs::path& working, bool stage_copy,
                     const LazyFile& library) {
    AsideForm out;
    if (srm_copy(format, working)) {
        bool ok = false;
        std::vector<uint8_t> data = platform::read_bytes(working, &ok);
        if (ok && data.size() == n64::kSrmSize) {
            flash_of_srm(format, &data);
            out.name = game_id + ".sav";
            out.bytes = std::move(data);
            return out;
        }
        // Not the core's size: kept as it is, under its own name.
        PV_LOG("%s has %zu bytes, not the core's %zu: set aside as it is", path_utf8(working).c_str(), data.size(),
               n64::kSrmSize);
    }
    if (gen2_clock_format(format) && stage_copy) {
        bool ok = false;
        std::vector<uint8_t> data = platform::read_bytes(working, &ok);
        if (ok) {
            std::string why;
            const bool whole = whole_cartridge(format, data);
            if (whole && keep_library_block(format, stage_copy, library, &data, &why)) {
                out.name = game_id + ".sav";
            } else {
                out.name = game_id + (whole ? "-sram-only.sav" : "-damaged.sav");
                PV_LOG("%s set aside as %s: %s", path_utf8(working).c_str(), out.name.c_str(),
                       whole ? why.c_str() : ("no whole save of " + game_id + " (" + std::to_string(data.size()) + " bytes)").c_str());
            }
            out.bytes = std::move(data);
        }
    }
    return out;
}

bool working_form(SaveFormat format, const fs::path& library, const fs::path& working, bool stage_copy, int64_t now,
                  std::vector<uint8_t>* data, std::vector<uint8_t>* rtc, std::string* err) {
    rtc->clear();
    if (!size_fits(format, library, data->size(), err)) return false;
    if (srm_copy(format, working)) *data = n64::srm_from_flash(*data);
    // A Game Boy Advance game: mGBA reads the flash alone. Its clock is the computer's, so the
    // clock kept after the flash goes nowhere; one that cannot be read is only noted.
    if (is_gen3_format(format)) {
        std::vector<uint8_t> flash, footer;
        if (!gen3::split(*data, &flash, &footer)) { // size_fits let only these sizes through
            if (err) *err = path_utf8(library) + " is no Game Boy Advance save";
            return false;
        }
        if (!footer.empty() && !gen3::read_footer(footer, nullptr))
            PV_LOG("the clock kept with %s cannot be read: taken as no clock", path_utf8(library).c_str());
        *data = std::move(flash);
        return true;
    }
    // Carts with a clock (Gold, Silver, Crystal): the game reads it from its own file. A Transfer
    // Pak cartridge gets the 32 KiB alone: the core keeps no clock, the block stays in the library.
    std::vector<uint8_t> sram, block;
    if (gen2_clock_format(format) && gen2::split(*data, &sram, &block)) {
        *data = std::move(sram);
        if (stage_copy || !gen2::gambatte_from_block(block, now, rtc)) rtc->clear();
    } else if (gen2_clock_format(format) && stage_copy) {
        if (err)
            *err = path_utf8(library) + " has " + std::to_string(data->size()) +
                   " bytes: no Gen 2 save with or without a clock, so it does not go into the Transfer Pak";
        return false;
    }
    return true;
}

bool differs_from_library(SaveFormat format, std::vector<uint8_t> w, FileBytes library) {
    std::vector<uint8_t>& c = library.bytes;
    std::vector<uint8_t> sram, block;
    flash_of_srm(format, &w);
    if (gen2_clock_format(format) && gen2::split(c, &sram, &block)) c = std::move(sram);
    if (is_gen3_format(format)) {
        std::vector<uint8_t> wf, cf, footer;
        if (gen3::split(w, &wf, &footer)) w = std::move(wf);
        if (gen3::split(c, &cf, &footer)) c = std::move(cf);
        if (!library.read) return !(w.size() == gen3::kFlashSize && gen3::never_saved(w)); // erased with no save yet: nothing new
    }
    return !library.read || w != c;
}

ImportCheck import_size(SaveFormat format, uintmax_t size, std::string* err) {
    if (format == SaveFormat::Battery) {
        if (size >= 1 && size <= kMaxBatteryImport) return ImportCheck::Ok;
        if (err) *err = std::to_string(size) + " bytes, a battery save has 1 to " + std::to_string(kMaxBatteryImport);
        return ImportCheck::WrongSize;
    }
    // The sizes of the game's own kind of save: a Game Boy one, or a Game Boy Advance one.
    const bool fits = is_gen3_format(format) ? size == gen3::kFlashSize || size == gen3::kFlashSize + gen3::kClockFooterSize
                                             : size == gen2::kSramSize || size == gen2::kSramSize + gen2::kShortClockBlockSize ||
                                                   size == gen2::kSramSize + gen2::kClockBlockSize;
    if (fits) return ImportCheck::Ok;
    if (err) *err = std::to_string(size) + " bytes, not the size of a save of this game";
    return ImportCheck::WrongSize;
}

ImportCheck import_form(SaveFormat format, const std::string& game_id, const std::string& file_name,
                        std::vector<uint8_t>* data, std::string* err) {
    // A battery save has no layout to check: its bytes are kept as they are. A DeSmuME .dsv keeps
    // its footer too; RetroArch hands the core only the core's own save size from the front.
    if (format == SaveFormat::Battery) {
        if (import_size(format, data->size(), err) != ImportCheck::Ok) return ImportCheck::WrongSize;
        return ImportCheck::Ok;
    }
    const SaveFormat found = detect_format(*data);
    if (found == SaveFormat::Unknown) {
        if (err) *err = "checksum mismatch";
        return ImportCheck::BadChecksum;
    }
    if (found != format) {
        if (err) *err = "not a " + game_id + " save";
        return ImportCheck::WrongGame;
    }
    std::vector<uint8_t> sram, block;
    if (is_gen3_format(format)) {
        // A Game Boy Advance save: the flash, and mGBA's clock footer only for a game with a clock.
        if (!gen3::split(*data, &sram, &block)) {
            if (err) *err = std::to_string(data->size()) + " bytes, not a Game Boy Advance save";
            return ImportCheck::WrongSize;
        }
        // A clock that cannot be read is left out, as is any clock for a game without one.
        if (!block.empty() && gen3_clock_format(format) && !gen3::read_footer(block, nullptr)) {
            PV_LOG("import %s: the clock after the save cannot be read, imported without it", file_name.c_str());
            block.clear();
        }
        if (!gen3_clock_format(format)) block.clear();
        *data = std::move(sram);
        data->insert(data->end(), block.begin(), block.end());
        return ImportCheck::Ok;
    }
    if (!gen2::split(*data, &sram, &block) || (format == SaveFormat::Gen1 && !block.empty())) {
        if (err) *err = std::to_string(data->size()) + " bytes, expected " + std::to_string(gen1::kSramSize);
        return ImportCheck::WrongSize;
    }
    *data = std::move(sram);
    data->insert(data->end(), block.begin(), block.end()); // a 44-byte block is now 48
    return ImportCheck::Ok;
}

namespace {
std::string lower_extension(const std::string& file_name) {
    std::string ext = path_utf8(fs::path(platform::path_from_utf8(file_name)).extension());
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    return ext;
}
} // namespace

ImportCheck n64_import_size(const std::string& file_name, uintmax_t size, std::string* err) {
    const std::string ext = lower_extension(file_name);
    if (ext == ".eep" || ext == ".sra" || ext == ".mpk") {
        if (err) *err = file_name + ": the game keeps its save in its FlashRAM, and a " + ext + " file holds none of it";
        return ImportCheck::WrongGame;
    }
    if (ext == ".srm") {
        if (size == n64::kSrmSize) return ImportCheck::Ok;
        if (err) *err = std::to_string(size) + " bytes, the core's .srm has " + std::to_string(n64::kSrmSize);
        return ImportCheck::WrongSize;
    }
    // A FlashRAM file alone (an emulator's .fla, 128 KiB): emulators write it in different byte orders,
    // and nothing in it tells which, so it is refused rather than read in the wrong one.
    if (ext == ".fla" || size == n64::kFlashSize) {
        if (err) *err = file_name + ": a FlashRAM file alone, whose byte order differs between emulators and cannot be told";
        return ImportCheck::BadChecksum;
    }
    if (size == n64::kSrmSize) return ImportCheck::Ok; // the core's save under another name
    if (err) *err = std::to_string(size) + " bytes, the core's .srm has " + std::to_string(n64::kSrmSize);
    return ImportCheck::WrongSize;
}

ImportCheck n64_import_form(const std::string& file_name, std::vector<uint8_t>* data, std::string* err) {
    if (const ImportCheck c = n64_import_size(file_name, data->size(), err); c != ImportCheck::Ok) return c;
    std::vector<uint8_t> srm = std::move(*data);
    const bool erased = std::all_of(srm.begin() + n64::kFlashOffset, srm.end(), [](uint8_t b) { return b == 0xFF; });
    if (erased) {
        if (err)
            *err = file_name + (n64::saved_outside_flash(srm) ? ": saved outside the FlashRAM (EEPROM, SRAM or Controller Pak), which the game does not use"
                                                              : ": its FlashRAM is still erased, so it holds no save");
        return ImportCheck::WrongGame;
    }
    // Only the FlashRAM is kept: the game writes nothing else.
    if (!std::equal(srm.begin(), srm.begin() + n64::kFlashOffset, n64::srm_from_flash({}).begin()))
        PV_LOG("import %s: its EEPROM, SRAM or Controller Paks hold data, which the game does not use: only its FlashRAM is kept",
               file_name.c_str());
    return n64::flash_from_srm(srm, data) ? ImportCheck::Ok : ImportCheck::WrongSize;
}

bool n64_export_form(const fs::path& file, std::vector<uint8_t>* data, std::string* err) {
    if (data->size() != n64::kFlashSize) {
        if (err) *err = path_utf8(file) + " has " + std::to_string(data->size()) + " bytes, not a FlashRAM";
        return false;
    }
    *data = n64::srm_from_flash(*data);
    return true;
}

ImportCheck gci_import_check(const std::vector<uint8_t>& gci, const std::vector<std::string>& disc_ids, std::string* err) {
    if (!gci_blocks_ok(gci)) {
        if (err) *err = "its block count does not match its length";
        return ImportCheck::WrongSize;
    }
    const std::string code((const char*)gci.data(), 4), maker((const char*)gci.data() + 4, 2);
    const bool fits = std::any_of(disc_ids.begin(), disc_ids.end(), [&](const std::string& d) {
        return d.size() == 6 && d.substr(0, 4) == code && d.substr(4, 2) == maker;
    });
    if (!fits) {
        if (err) *err = "the file is of game " + code + maker + ", not of this disc";
        return ImportCheck::WrongGame;
    }
    return ImportCheck::Ok;
}

ImportCheck restore_check(SaveFormat format, const fs::path& backup, std::vector<uint8_t>* data, std::string* err) {
    if (!size_fits(format, backup, data->size(), err)) return ImportCheck::WrongSize;
    if (is_gen3_format(format)) {
        std::vector<uint8_t> flash, footer;
        gen3::split(*data, &flash, &footer);
        if (gen3::never_saved(flash) || gen3::detect(flash) == gen3::Layout::None) {
            if (err) *err = path_utf8(backup) + " is no whole save";
            return ImportCheck::BadChecksum;
        }
        if (!gen3_clock_format(format)) *data = std::move(flash);
    }
    return ImportCheck::Ok;
}

void keep_current_clock(SaveFormat format, const std::vector<uint8_t>& current, std::vector<uint8_t>* data) {
    std::vector<uint8_t> sram, block, clock;
    if (gen2_clock_format(format) && gen2::split(*data, &sram, &block) && block.empty() && gen2::split(current, &sram, &clock))
        data->insert(data->end(), clock.begin(), clock.end());
    if (gen3_clock_format(format) && gen3::split(*data, &sram, &block) && block.empty() && gen3::split(current, &sram, &clock))
        data->insert(data->end(), clock.begin(), clock.end());
}

bool export_form(SaveFormat format, const fs::path& file, std::vector<uint8_t>* data, std::string* err) {
    // A Nintendo 64 game's own save goes out as the core's .srm; a Game Boy Advance save as the plain
    // flash, which every emulator and save tool reads.
    if (format == SaveFormat::Stadium) return n64_export_form(file, data, err);
    if (!is_gen3_format(format)) return true;
    std::vector<uint8_t> flash, footer;
    if (!gen3::split(*data, &flash, &footer)) {
        if (err) *err = path_utf8(file) + " is no Game Boy Advance save";
        return false;
    }
    *data = std::move(flash);
    return true;
}

bool clock_only_differs(const std::vector<uint8_t>& older, const std::vector<uint8_t>& newer, bool* newer_has_clock) {
    std::vector<uint8_t> a, b, old_clock, clock;
    if ((gen2::split(older, &a, &old_clock) && gen2::split(newer, &b, &clock) && a == b) ||
        (gen3::split(older, &a, &old_clock) && gen3::split(newer, &b, &clock) && a == b)) {
        *newer_has_clock = !clock.empty();
        return true;
    }
    return false;
}

} // namespace pv::app
