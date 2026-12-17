#include "SaveLibrary.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <set>

#include "../platform/Fs.hpp"
#include "../platform/Log.hpp"
#include "Gen2Save.hpp"
#include "Gen3Save.hpp"
#include "Json.hpp"
#include "N64Stage.hpp"

namespace pv::app {

using platform::path_from_utf8;
using platform::path_utf8;

SaveLibrary::SaveLibrary(DataPaths paths, MetadataWriter write_metadata)
    : m_paths(std::move(paths)), m_write_metadata(std::move(write_metadata)) {}

int64_t SaveLibrary::unix_now() const { return m_now ? m_now() : (int64_t)std::time(nullptr); }

fs::path rtc_companion(const fs::path& save_file) {
    fs::path p = save_file;
    p.replace_extension(".rtc");
    return p;
}

namespace {
// The ROM scan's layout in library.json: 2 tells GameCube discs and the Game Boy Advance BIOS apart.
constexpr int kRomScanVersion = 3;
bool game_has_clock(const std::string& game_id) {
    const SaveFormat f = format_for_game(game_id);
    return f == SaveFormat::GoldSilver || f == SaveFormat::Crystal;
}

bool gen3_game(const std::string& game_id) { return is_gen3_format(format_for_game(game_id)); }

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

// A Gen 3 copy (mGBA's .srm, a set-aside copy or a copy being stored: the 128 KiB flash, with or
// without a clock footer) in the library's form: the flash, then for a game with a clock the
// footer of a clock read `now` (mGBA's clock is the computer's, so it tells when the game last
// saved). False, with the reason, for any other size, a flash still erased, or one with no whole
// copy of the game's save: nothing may be stored then.
bool gen3_library_form(const std::string& game_id, const fs::path& working, int64_t now, std::vector<uint8_t>* data,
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
    if (gen3_has_clock(game_id) && local_time(now, &local)) {
        const std::vector<uint8_t> clock = gen3::footer_at(now, local);
        data->insert(data->end(), clock.begin(), clock.end());
    } else if (gen3_has_clock(game_id)) {
        PV_LOG("the local time is unknown: %s is stored without its clock", path_utf8(working).c_str());
    }
    return true;
}

// Turns the bytes of the working copy `working` into the library's form: for a
// Gen 2 game, the clock from the .rtc beside it (either form, read at `now`) is
// appended. No .rtc, or one that is not a clock: no block. False (and `data`
// unchanged) only when the .rtc is there but cannot be read.
bool append_clock(const std::string& game_id, const fs::path& working, int64_t now, std::vector<uint8_t>* data,
                  std::string* err) {
    std::error_code ec;
    const fs::path rtc = rtc_companion(working);
    if (!game_has_clock(game_id) || data->size() != gen2::kSramSize || !fs::is_regular_file(rtc, ec)) return true;
    bool ok = false;
    const std::vector<uint8_t> clock = platform::read_bytes(rtc, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(rtc);
        return false;
    }
    std::vector<uint8_t> block;
    if (gen2::block_from_clock_file(clock, now, &block)) data->insert(data->end(), block.begin(), block.end());
    else PV_LOG("%s is not a clock file (%zu bytes): the save is kept without its clock", path_utf8(rtc).c_str(), clock.size());
    return true;
}

// A staged Transfer Pak copy of a Gen 2 cartridge holds the 32 KiB of RAM alone: the library's
// own block, as the save has it now, goes back after it byte for byte (none when it has none), and
// no clock is ever made from the session. False, with the reason, when the library's save cannot
// be read or is no Gen 2 save with or without a block: then nothing may be stored from the copy.
// The save is locked from the start of the session until it is stored, recovered or set aside, and
// the library changes no locked save, so the block is the one the session started with unless
// the file was changed outside Poke Vault.
bool keep_library_block(const std::string& game_id, const fs::path& working, const fs::path& canonical,
                        std::vector<uint8_t>* data, std::string* err) {
    if (!game_has_clock(game_id) || !n64::staged_cart(working) || data->size() != gen2::kSramSize) return true;
    bool ok = false;
    std::vector<uint8_t> sram, block;
    const std::vector<uint8_t> library = platform::read_bytes(canonical, &ok);
    if (!ok || !gen2::split(library, &sram, &block)) {
        *err = "the clock of " + path_utf8(canonical) + " cannot be read (" + (ok ? std::to_string(library.size()) + " bytes" : "no file") +
               "), so the cartridge's copy is not stored without it";
        PV_LOG("%s", err->c_str());
        return false;
    }
    data->insert(data->end(), block.begin(), block.end());
    return true;
}

// Whether `data` (32 KiB, no clock) is a whole save of a Game Boy game: the checks of its own generation.
bool whole_cartridge(const std::string& game_id, const std::vector<uint8_t>& data) {
    if (data.size() != gen1::kSramSize) return false;
    switch (format_for_game(game_id)) {
    case SaveFormat::Gen1: return gen1::check(data) == gen1::Check::Ok;
    case SaveFormat::GoldSilver: return gen2::detect(data) == gen2::Layout::GoldSilver;
    case SaveFormat::Crystal: return gen2::detect(data) == gen2::Layout::Crystal;
    default: return false;
    }
}
} // namespace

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
        {"battery", SaveFormat::Battery},   {"none", SaveFormat::Unknown}};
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

bool has_own_save(const std::string& game_id) {
    const SaveFormat f = format_for_game(game_id);
    return f == SaveFormat::Stadium || f == SaveFormat::GameCube;
}

bool gci_size_ok(size_t size) { return size > 64 && (size - 64) % 0x2000 == 0 && (size - 64) / 0x2000 <= 2043; }

bool gci_blocks_ok(const std::vector<uint8_t>& gci) {
    return gci_size_ok(gci.size()) && gci.size() == 64 + (((size_t)gci[0x38] << 8) | gci[0x39]) * 0x2000;
}

bool is_gen3_format(SaveFormat f) {
    return f == SaveFormat::RubySapphire || f == SaveFormat::Emerald || f == SaveFormat::FireRedLeafGreen;
}

bool gen3_has_clock(const std::string& game_id) {
    const SaveFormat f = format_for_game(game_id);
    return f == SaveFormat::RubySapphire || f == SaveFormat::Emerald;
}

namespace {
// A working copy's bytes in the library's form: the game runtime's .srm of a Nintendo 64 game
// becomes the FlashRAM the library keeps. Anything else stays as it is.
void library_form(const std::string& game_id, std::vector<uint8_t>* data) {
    std::vector<uint8_t> flash;
    if (format_for_game(game_id) == SaveFormat::Stadium && data->size() == n64::kSrmSize && n64::flash_from_srm(*data, &flash))
        *data = std::move(flash);
}
// The game runtime keeps a Nintendo 64 game's save as the core's .srm.
bool srm_working_copy(const std::string& game_id, const fs::path& working) {
    std::string ext = path_utf8(working.extension());
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    return format_for_game(game_id) == SaveFormat::Stadium && ext == ".srm";
}
} // namespace

std::vector<fs::path> SaveLibrary::load(std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<fs::path> quarantined;
    m_saves.clear();
    m_cartridges.clear();
    m_locks.clear();
    m_installed.clear();
    m_rom_folder.clear();
    m_rom_files.clear();
    std::error_code ec;
    if (!fs::exists(m_paths.library(), ec)) return quarantined;
    std::string perr;
    Json j = Json::parse(platform::read_text(m_paths.library()), &perr);
    if (!perr.empty()) {
        // Keep the unreadable file for inspection and start a new index.
        fs::path aside = m_paths.library();
        aside += ".broken-" + platform::timestamp_compact();
        fs::rename(m_paths.library(), aside, ec);
        if (err) *err = "library.json unreadable (" + perr + "), moved to " + path_utf8(aside);
        return quarantined;
    }
    for (const Json& s : j["saves"].items()) {
        SaveRecord r;
        r.id = s["id"].as_string();
        r.game_id = s["gameId"].as_string();
        r.file = s["file"].as_string();
        r.last_played = s["lastPlayed"].as_string();
        r.created = s["created"].as_string("");
        r.imported_from = s["importedFrom"].as_string("");
        r.deleted = s["deleted"].as_bool(false);
        r.deleted_at = s["deletedAt"].as_string("");
        r.linked = s["linked"].as_bool(false);
        r.layout = s["layout"].as_string("");
        if (const std::string now = layout_of_game(r.game_id); !now.empty()) r.layout = now;
        if (r.id.empty() || r.game_id.empty() || r.file.empty()) continue;
        m_saves[r.id] = r;
    }
    for (const auto& kv : j["cartridges"].members()) {
        if (!kv.second.is_string()) continue;
        auto it = m_saves.find(kv.second.as_string());
        // A cartridge only ever holds a live save of its own game.
        if (it != m_saves.end() && !it->second.deleted && it->second.game_id == kv.first)
            m_cartridges[kv.first] = it->second.id;
    }
    for (const Json& g : j["installed"].items()) {
        if (g["id"].is_string()) m_installed.push_back(g["id"].as_string());
    }
    m_rom_folder = j["romScan"]["folder"].as_string("");
    // A scan from before GameCube discs and the Game Boy Advance BIOS were told apart: the files it
    // did not recognise are looked at again.
    const bool old_scan = j["romScan"]["version"].as_int(1) < kRomScanVersion;
    for (const Json& f : j["romScan"]["files"].items()) {
        RomEntry e;
        e.path = f["path"].as_string("");
        e.size = (uint64_t)f["size"].as_number(0);
        e.mtime = f["mtime"].as_string("");
        e.game_id = f["gameId"].as_string("");
        e.inner = f["inner"].as_string("");
        e.sha1 = f["sha1"].as_string("");
        e.like = f["like"].as_string("");
        e.like_detail = f["likeDetail"].as_string("");
        e.problem = f["problem"].as_string("");
        e.disc_id = f["discId"].as_string("");
        e.disc_revision = f["discRevision"].is_number() ? f["discRevision"].as_int(-1) : -1;
        e.ra_hash = f["raHash"].as_string("");
        e.bios = f["bios"].is_bool() && f["bios"].as_bool();
        e.not_game = f["notGame"].as_string("");
        e.not_game_label = f["notGameLabel"].as_string("");
        if (old_scan && !e.recognised()) continue;
        if (!e.path.empty() && !e.mtime.empty()) m_rom_files.push_back(std::move(e));
    }
    // Stale locks: the previous host ended while a game held these saves.
    const std::set<std::string> stored = finish_storing_locked(j["locks"]);
    for (const auto& kv : j["locks"].members()) {
        std::string save_id = kv.first;
        if (stored.count(save_id)) continue;
        std::string instance = kv.second["instanceId"].as_string();
        fs::path working = path_from_utf8(kv.second["working"].as_string());
        std::string qerr;
        fs::path q = quarantine_locked(save_id, instance, working, &qerr);
        if (!q.empty()) quarantined.push_back(q);
        PV_LOG("stale lock on save '%s' (instance %s): working copy %s", save_id.c_str(), instance.c_str(),
               q.empty() ? (qerr.empty() ? "absent" : qerr.c_str()) : ("quarantined at " + path_utf8(q)).c_str());
    }
    // The copies of a finished set go only once library.json no longer names them: until then the
    // next start stores the same copies again.
    if (j["locks"].size() > 0 && persist_locked()) {
        for (const std::string& id : stored) fs::remove(path_from_utf8(j["locks"][id]["working"].as_string()), ec);
    }
    fold_old_clocks_locked();
    touch();
    return quarantined;
}

// The host ended while it replaced the saves of one session, so some may be new and some old. Every
// copy had passed its checks by then: stores them all again.
std::set<std::string> SaveLibrary::finish_storing_locked(const Json& locks) {
    std::vector<platform::FileChange> changes;
    std::set<std::string> ids;
    for (const auto& [save_id, l] : locks.members()) {
        auto it = m_saves.find(save_id);
        if (!l["storing"].as_bool(false) || it == m_saves.end()) continue;
        bool ok = false;
        changes.push_back({canonical_locked(it->second), platform::read_bytes(path_from_utf8(l["working"].as_string()), &ok)});
        library_form(it->second.game_id, &changes.back().data);
        ids.insert(save_id);
        if (!ok || changes.back().data.empty()) {
            PV_LOG("storing the saves of the last session was interrupted, and the copy of '%s' is gone", save_id.c_str());
            return {};
        }
        // The same checks as when the session stored them: a Game Boy cartridge whole, a Nintendo 64
        // game's own save in the library's form. Only saves that changed were being stored.
        std::vector<uint8_t>& data = changes.back().data;
        const SaveFormat format = format_for_game(it->second.game_id);
        // A game the catalogue no longer has: where its save belongs is not known, so nothing is
        // stored and the copies are set aside.
        if (format == SaveFormat::Unknown) {
            PV_LOG("storing the saves of the last session was interrupted, and '%s' cannot be finished: %s is not in the catalogue",
                   save_id.c_str(), it->second.game_id.c_str());
            return {};
        }
        const fs::path working = path_from_utf8(l["working"].as_string());
        const bool staged = n64::staged_cart(working);
        std::string why;
        const bool whole = format == SaveFormat::Gen1      ? whole_cartridge(it->second.game_id, data)
                           : format == SaveFormat::Stadium ? data.size() == kStadiumSaveSize
                           : format == SaveFormat::GameCube ? gci_blocks_ok(data)
                           : is_gen3_format(format)        ? gen3_library_form(it->second.game_id, working, unix_now(), &data, &why)
                           : staged                        ? whole_cartridge(it->second.game_id, data)
                                                           : true;
        if (whole && !keep_library_block(it->second.game_id, working, changes.back().target, &data, &why)) {
            PV_LOG("storing the saves of the last session was interrupted, and '%s' cannot be finished: %s", save_id.c_str(), why.c_str());
            return {};
        }
        if (!whole) {
            PV_LOG("storing the saves of the last session was interrupted, and the copy of '%s' is not a whole save",
                   save_id.c_str());
            return {};
        }
    }
    if (changes.empty()) return ids;
    const platform::FilesWritten w = platform::write_files_together(changes);
    PV_LOG("storing the saves of the last session was interrupted: %s", w.ok ? "finished now" : w.error.c_str());
    if (!w.ok) return {};
    for (const std::string& id : ids) m_saves[id].last_played = platform::timestamp_human();
    return ids;
}

// The library used to keep a Gen 2 save's clock as <save stem>.rtc beside it.
// Moves each one into the block at the end of its save. One that cannot be folded in is moved
// once into old-clock-files\ in the data folder (never deleted), so it is not looked at again.
// (Not into quarantine\: every file there would be offered as a set-aside copy of a save.)
void SaveLibrary::fold_old_clocks_locked() {
    std::error_code ec;
    for (const auto& [id, r] : m_saves) {
        if (r.deleted || !game_has_clock(r.game_id)) continue;
        const fs::path sav = canonical_locked(r), rtc = rtc_companion(sav);
        if (!fs::is_regular_file(rtc, ec) || !fs::is_regular_file(sav, ec)) continue;
        auto leave = [&](const std::string& why, bool for_good = true) {
            if (!for_good) { // may work at the next start
                PV_LOG("old clock file %s left in place: %s", path_utf8(rtc).c_str(), why.c_str());
                return;
            }
            const fs::path to = m_paths.root / "old-clock-files" / (path_utf8(rtc.stem()) + "-" + platform::timestamp_compact() + ".rtc");
            std::error_code e2;
            fs::create_directories(to.parent_path(), e2);
            fs::rename(rtc, to, e2);
            PV_LOG("old clock file %s not folded into its save (%s): %s", path_utf8(rtc).c_str(), why.c_str(),
                   e2 ? ("left in place, " + e2.message()).c_str() : ("moved to " + path_utf8(to)).c_str());
        };
        bool ok_rtc = false, ok_sav = false;
        const std::vector<uint8_t> clock = platform::read_bytes(rtc, &ok_rtc);
        std::vector<uint8_t> data = platform::read_bytes(sav, &ok_sav), sram, have, block;
        if (!ok_rtc || !ok_sav) {
            leave("cannot read it or its save", false);
            continue;
        }
        if (!gen2::block_from_engine(clock, &block)) {
            leave("not a clock file (" + std::to_string(clock.size()) + " bytes)");
            continue;
        }
        if (!gen2::split(data, &sram, &have)) {
            leave("its save has " + std::to_string(data.size()) + " bytes");
            continue;
        }
        if (have.empty()) {
            data.insert(data.end(), block.begin(), block.end());
            std::string err;
            if (!platform::write_file_atomic(sav, data.data(), data.size(), &err)) {
                leave(err, false);
                continue;
            }
            PV_LOG("clock of save '%s' moved from its .rtc file into the save", id.c_str());
        } else if (have != block) {
            leave("its save already has a clock");
            continue;
        } // else: an earlier fold stopped before removing the .rtc
        fs::remove(rtc, ec);
        if (ec) leave(ec.message(), false);
    }
}

void SaveLibrary::set_rom_scan(const std::string& folder, const std::vector<RomEntry>& files) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_rom_folder = folder;
    m_rom_files = files;
    persist_locked();
}

std::vector<RomEntry> SaveLibrary::rom_scan(std::string* folder) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (folder) *folder = m_rom_folder;
    return m_rom_files;
}

void SaveLibrary::set_installed(const std::vector<InstalledGame>& games) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_installed.clear();
    for (const InstalledGame& g : games) {
        m_installed.push_back(g.game.id);
        if (m_cartridges.count(g.game.id)) continue;
        // A game with no save layout (never played) gets no save.
        if (format_for_game(g.game.id) == SaveFormat::Unknown) continue;
        // A cartridge always holds one save; the first one is named after the game.
        auto it = m_saves.find(g.game.id);
        if (it != m_saves.end() && !it->second.deleted && it->second.game_id == g.game.id) {
            m_cartridges[g.game.id] = it->second.id;
            continue;
        }
        SaveRecord r;
        r.id = it == m_saves.end() ? g.game.id : next_id_locked(g.game.id);
        r.game_id = g.game.id;
        r.layout = layout_of_game(g.game.id);
        r.file = r.id + (format_for_game(g.game.id) == SaveFormat::GameCube ? ".gci" : ".sav");
        r.created = platform::timestamp_human();
        m_saves[r.id] = r;
        m_cartridges[g.game.id] = r.id;
    }
    persist_locked();
    touch();
}

std::string SaveLibrary::cartridge_save(const std::string& game_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_cartridges.find(game_id);
    return it == m_cartridges.end() ? std::string() : it->second;
}

std::optional<SaveRecord> SaveLibrary::record(const std::string& save_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end()) return std::nullopt;
    return it->second;
}

fs::path SaveLibrary::canonical_path(const std::string& save_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end()) return fs::path();
    return canonical_locked(it->second);
}

fs::path SaveLibrary::canonical_locked(const SaveRecord& r) const {
    return (own_folder_locked(r) ? m_paths.gamedata(r.game_id) : m_paths.saves()) / path_from_utf8(r.file);
}

bool SaveLibrary::own_folder_locked(const SaveRecord& r) const {
    auto own = [](SaveFormat f) { return f == SaveFormat::Stadium || f == SaveFormat::GameCube; };
    if (!layout_of_game(r.game_id).empty()) return has_own_save(r.game_id);
    if (!r.layout.empty()) return own(layout_format(r.layout));
    // An older record of a game the catalogue does not have: where its file is.
    std::error_code ec;
    const fs::path file = path_from_utf8(r.file);
    return fs::exists(m_paths.gamedata(r.game_id) / file, ec) && !fs::exists(m_paths.saves() / file, ec);
}

bool SaveLibrary::refuse_missing_game(const std::string& game_id, std::string* err) const {
    if (!layout_of_game(game_id).empty()) return false;
    if (err) *err = game_id + " is not in the catalogue: its saves are kept as they are until it is back";
    return true;
}

// A save of another size is never given to a Nintendo 64 game and never kept: it
// would read it as garbage or lose the part that is missing.
bool SaveLibrary::check_size(const SaveRecord& r, const fs::path& file, size_t size, std::string* err) const {
    if (gen3_game(r.game_id)) {
        if (size == gen3::kFlashSize || size == gen3::kFlashSize + gen3::kClockFooterSize) return true;
        if (err)
            *err = path_utf8(file) + " has " + std::to_string(size) + " bytes, a Game Boy Advance save has " +
                   std::to_string(gen3::kFlashSize) + " (and " + std::to_string(gen3::kClockFooterSize) + " for its clock)";
        return false;
    }
    if (format_for_game(r.game_id) == SaveFormat::GameCube) {
        if (gci_size_ok(size)) return true;
        if (err) *err = path_utf8(file) + " has " + std::to_string(size) + " bytes: no GameCube memory card file";
        return false;
    }
    if (!has_own_save(r.game_id) || size == kStadiumSaveSize) return true;
    if (err)
        *err = path_utf8(file) + " has " + std::to_string(size) + " bytes, a save of this game has " +
               std::to_string(kStadiumSaveSize);
    return false;
}

bool SaveLibrary::has_save_data(const std::string& save_id) const {
    fs::path p = canonical_path(save_id);
    std::error_code ec;
    return !p.empty() && fs::is_regular_file(p, ec) && fs::file_size(p, ec) > 0;
}

bool SaveLibrary::acquire(const std::string& save_id, const std::string& instance_id, const fs::path& working) {
    return acquire_all({SaveUse{save_id, working, 0}}, instance_id, nullptr, nullptr) == LockResult::Ok;
}

LockResult SaveLibrary::acquire_all(const std::vector<SaveUse>& uses, const std::string& instance_id,
                                    std::string* refused, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::set<std::string> ids;
    for (const SaveUse& u : uses) {
        auto it = m_saves.find(u.save_id);
        const bool missing = it == m_saves.end() || it->second.deleted;
        if (!missing && !m_locks.count(u.save_id) && ids.insert(u.save_id).second) continue;
        if (refused) *refused = u.save_id;
        const auto held = m_locks.find(u.save_id);
        if (!missing && held != m_locks.end() && held->second.waiting) {
            if (err) *err = "save '" + u.save_id + "' waits to finish storing at the next start";
            return LockResult::Waiting;
        }
        if (err) *err = "save '" + u.save_id + (missing ? "' does not exist" : "' is not free");
        return missing ? LockResult::NoSuchSave : LockResult::InUse;
    }
    for (const SaveUse& u : uses) m_locks[u.save_id] = SaveLock{instance_id, path_utf8(u.working)};
    // Without the locks on disk, a host that ends early would not find the copies again.
    std::string why;
    if (persist_locked(&why)) return LockResult::Ok;
    for (const SaveUse& u : uses) m_locks.erase(u.save_id);
    if (refused) refused->clear();
    if (err) *err = why.empty() ? "library.json could not be written" : why;
    return LockResult::NotRecorded;
}

// A save whose set of files was left half stored keeps its lock (and its mark on disk) until the
// next start finishes the set from the working copies.
bool SaveLibrary::release_locked(const std::string& save_id) {
    auto it = m_locks.find(save_id);
    if (it == m_locks.end() || it->second.waiting) return false;
    m_locks.erase(it);
    return true;
}

bool SaveLibrary::store_waiting(const std::string& save_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_locks.find(save_id);
    return it != m_locks.end() && it->second.waiting;
}

bool SaveLibrary::store_waiting_in(const std::string& instance_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const auto& [id, l] : m_locks)
        if (l.waiting && l.instance_id == instance_id) return true;
    return false;
}

void SaveLibrary::release_all(const std::vector<SaveUse>& uses) {
    std::lock_guard<std::mutex> lock(m_mutex);
    size_t released = 0;
    for (const SaveUse& u : uses) released += release_locked(u.save_id);
    if (released) persist_locked();
}

void SaveLibrary::release(const std::string& save_id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (release_locked(save_id)) persist_locked();
}

bool SaveLibrary::is_locked(const std::string& save_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_locks.count(save_id) > 0;
}

bool SaveLibrary::prepare_working_copy(const std::string& save_id, const fs::path& working, std::string* err) {
    const std::optional<SaveRecord> rec = record(save_id);
    if (!rec) {
        if (err) *err = "no save record '" + save_id + "'";
        return false;
    }
    const fs::path canonical = canonical_path(save_id);
    std::error_code ec;
    fs::create_directories(working.parent_path(), ec);
    fs::remove(working, ec);
    fs::remove(rtc_companion(working), ec);
    if (!fs::exists(canonical, ec)) return true; // fresh start: the game creates its save on first write
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(canonical, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(canonical);
        return false;
    }
    if (!check_size(*rec, canonical, data.size(), err)) return false;
    if (srm_working_copy(rec->game_id, working)) data = n64::srm_from_flash(data);
    // A Game Boy Advance game: mGBA reads the flash alone. Its clock is the computer's, so the
    // clock kept after the flash goes nowhere; one that cannot be read is only noted.
    if (gen3_game(rec->game_id)) {
        std::vector<uint8_t> flash, footer;
        if (!gen3::split(data, &flash, &footer)) { // check_size let only these sizes through
            if (err) *err = path_utf8(canonical) + " is no Game Boy Advance save";
            return false;
        }
        if (!footer.empty() && !gen3::read_footer(footer, nullptr))
            PV_LOG("the clock kept with %s cannot be read: taken as no clock", path_utf8(canonical).c_str());
        return platform::write_file_atomic(working, flash.data(), flash.size(), err);
    }
    // Carts with a clock (Gold, Silver, Crystal): the game reads it from its own file. A Transfer
    // Pak cartridge gets the 32 KiB alone: the core keeps no clock, the block stays in the library.
    std::vector<uint8_t> sram, block, rtc;
    const bool staged = n64::staged_cart(working);
    if (game_has_clock(rec->game_id) && gen2::split(data, &sram, &block)) {
        data = std::move(sram);
        const bool made = !staged && gen2::gambatte_from_block(block, unix_now(), &rtc);
        if (made &&
            !platform::write_file_atomic(rtc_companion(working), rtc.data(), rtc.size(), err))
            return false;
    } else if (game_has_clock(rec->game_id) && staged) {
        if (err)
            *err = path_utf8(canonical) + " has " + std::to_string(data.size()) +
                   " bytes: no Gen 2 save with or without a clock, so it does not go into the Transfer Pak";
        return false;
    }
    return platform::write_file_atomic(working, data.data(), data.size(), err);
}

bool SaveLibrary::differs_from_canonical(const std::string& save_id, const fs::path& working) const {
    std::error_code ec;
    if (!fs::is_regular_file(working, ec)) return false;
    bool ok_w = false, ok_c = false;
    std::vector<uint8_t> w = platform::read_bytes(working, &ok_w);
    std::vector<uint8_t> c = platform::read_bytes(canonical_path(save_id), &ok_c), sram, block;
    const std::optional<SaveRecord> rec = record(save_id);
    if (rec) library_form(rec->game_id, &w);
    if (rec && game_has_clock(rec->game_id) && gen2::split(c, &sram, &block)) c = std::move(sram);
    if (rec && gen3_game(rec->game_id)) {
        std::vector<uint8_t> wf, cf, footer;
        if (gen3::split(w, &wf, &footer)) w = std::move(wf);
        if (gen3::split(c, &cf, &footer)) c = std::move(cf);
        if (!ok_c) return !(w.size() == gen3::kFlashSize && gen3::never_saved(w)); // erased with no save yet: nothing new
    }
    return !ok_c || w != c;
}

bool SaveLibrary::commit(const std::string& save_id, const fs::path& working, std::string* err) {
    const CommitResult r = commit_all({SaveUse{save_id, working, 0}});
    if (!r.ok && err) *err = r.error;
    return r.ok;
}

// What the library would store for one save of a session. `data` stays empty when the game never
// wrote one, which is an error only where a copy has to be.
bool SaveLibrary::read_working_copy(const SaveRecord& r, const SaveUse& use, bool must_exist, std::vector<uint8_t>* data,
                                    std::string* err) const {
    std::error_code ec;
    if (!fs::is_regular_file(use.working, ec)) {
        if (!must_exist) return true;
        *err = "the working copy " + path_utf8(use.working) + " is missing";
        return false;
    }
    bool ok = false;
    *data = platform::read_bytes(use.working, &ok);
    if (!ok) {
        *err = "cannot read the working copy " + path_utf8(use.working);
        return false;
    }
    if (srm_working_copy(r.game_id, use.working) && data->size() != n64::kSrmSize && !data->empty()) {
        *err = path_utf8(use.working) + " has " + std::to_string(data->size()) + " bytes, the core's save has " +
               std::to_string(n64::kSrmSize);
        return false;
    }
    if (srm_working_copy(r.game_id, use.working) && n64::saved_outside_flash(*data)) {
        // Kept from the library: a save there would be lost, as the library keeps the FlashRAM only.
        PV_LOG("warning: save '%s': the game saved outside its FlashRAM (EEPROM, SRAM or Controller Pak), which is not "
               "kept; the library's save is left as it was", r.id.c_str());
        data->clear();
        return true;
    }
    library_form(r.game_id, data);
    if (!check_size(r, use.working, data->size(), err)) return false;
    if (format_for_game(r.game_id) == SaveFormat::GameCube && !gci_blocks_ok(*data)) {
        *err = path_utf8(use.working) + ": its block count does not match its length";
        return false;
    }
    if (use.port > 0 && !whole_cartridge(r.game_id, *data)) {
        *err = path_utf8(use.working) + (data->size() != gen1::kSramSize
                                             ? " has " + std::to_string(data->size()) + " bytes instead of " + std::to_string(gen1::kSramSize)
                                             : std::string(" is no whole save: its checksum is wrong"));
        return false;
    }
    if (data->empty() && platform::path_utf8(use.working.extension()) == ".eep") {
        // PokeMini's EEPROM file, written empty: nothing to store, the library's save stays.
        PV_LOG("save '%s': the core left an empty EEPROM file; the library's save is left as it was", r.id.c_str());
        return true;
    }
    if (data->empty()) {
        *err = "the working copy " + path_utf8(use.working) + " is empty";
        return false;
    }
    if (n64::staged_cart(use.working)) return keep_library_block(r.game_id, use.working, canonical_path(r.id), data, err);
    if (gen3_game(r.game_id)) {
        // The core writes its whole flash at the end, erased when the game never saved: with no save
        // yet that is nothing to store (commit_all leaves it out). Over a save it is never stored.
        std::vector<uint8_t> flash, footer;
        if (gen3::split(*data, &flash, &footer) && gen3::never_saved(flash) && !fs::exists(canonical_path(r.id), ec)) {
            *data = std::move(flash);
            return true;
        }
        return gen3_library_form(r.game_id, use.working, unix_now(), data, err);
    }
    return append_clock(r.game_id, use.working, unix_now(), data, err);
}

CommitResult SaveLibrary::commit_all(const std::vector<SaveUse>& uses, const platform::ReplaceStep& replace) {
    CommitResult out;
    auto fail = [&](const std::string& save_id, const std::string& why) {
        out.ok = false;
        out.failed_save = save_id;
        out.error = why;
        return out;
    };
    std::vector<platform::FileChange> changes;
    std::vector<std::string> ids;
    for (const SaveUse& u : uses) {
        const std::optional<SaveRecord> rec = record(u.save_id);
        if (!rec) return fail(u.save_id, "no save record '" + u.save_id + "'");
        const fs::path canonical = canonical_path(u.save_id);
        std::error_code ec;
        const bool must_exist = u.port > 0 || (uses.size() > 1 && fs::exists(canonical, ec));
        platform::FileChange c{canonical, {}};
        std::string why;
        if (!read_working_copy(*rec, u, must_exist, &c.data, &why)) return fail(u.save_id, why);
        if (c.data.empty()) { // the game never saved in this session
            PV_LOG("save '%s': nothing to store from the session, the library's save is left as it was", u.save_id.c_str());
            continue;
        }
        // A Transfer Pak cartridge is stored only when Stadium changed more than what it writes on
        // every boot, a Nintendo 64 game's own save only when it changed at all: a look at the
        // game makes no new version.
        // A Game Boy Advance save likewise, by its flash: the clock after it is new every time.
        if (gen3_game(rec->game_id)) {
            bool had = false;
            const std::vector<uint8_t> before = platform::read_bytes(canonical, &had);
            std::vector<uint8_t> a, b, fa, fb;
            if (had && gen3::split(before, &a, &fa) && gen3::split(c.data, &b, &fb) && a == b) {
                PV_LOG("save '%s' unchanged by the session: not stored", u.save_id.c_str());
                continue;
            }
            // The core writes its whole flash at the end, erased (all 0xFF) when the game never saved.
            if (!had && gen3::split(c.data, &b, &fb) && gen3::never_saved(b)) {
                PV_LOG("save '%s' still empty after the session: not stored", u.save_id.c_str());
                continue;
            }
        }
        if (u.port > 0 || has_own_save(rec->game_id)) {
            bool had = false;
            const std::vector<uint8_t> before = platform::read_bytes(canonical, &had);
            if (had && (u.port > 0 ? !n64::cart_changed(before, c.data) : before == c.data)) {
                PV_LOG("save '%s' unchanged by the session: not stored", u.save_id.c_str());
                continue;
            }
            // No save yet, and the game never wrote one: its FlashRAM is still erased.
            if (!had && u.port == 0 && std::all_of(c.data.begin(), c.data.end(), [](uint8_t b) { return b == 0xFF; })) {
                PV_LOG("save '%s' still empty after the session: not stored", u.save_id.c_str());
                continue;
            }
        }
        changes.push_back(std::move(c));
        ids.push_back(u.save_id);
    }
    if (changes.empty()) return out;
    // Several files cannot be replaced in one step. Until all are, library.json says so, see
    // finish_storing_locked(): a host that ends between two replacements finishes them at its next
    // start. Without that mark on disk nothing is replaced.
    auto mark = [&](bool storing, std::string* err) {
        if (ids.size() < 2) return true;
        std::lock_guard<std::mutex> lock(m_mutex);
        for (const std::string& id : ids)
            if (auto it = m_locks.find(id); it != m_locks.end()) it->second.storing = storing;
        if (persist_locked(err)) return true;
        if (storing) // as it was before: nothing is being stored
            for (const std::string& id : ids)
                if (auto it = m_locks.find(id); it != m_locks.end()) it->second.storing = false;
        return false;
    };
    if (std::string why; !mark(true, &why)) {
        PV_LOG("saves of the session not stored: library.json could not be marked: %s", why.c_str());
        return fail(ids[0], "library.json could not be written, so no save was stored: " + why);
    }
    platform::FilesWritten w = platform::write_files_together(changes, replace);
    if (!w.ok && !w.not_restored.empty()) {
        // Some files are new, some old. Every copy passed its checks: storing them all again
        // finishes the set.
        PV_LOG("saves of the session left half stored (%zu could not be put back): storing them again", w.not_restored.size());
        const platform::FilesWritten again = platform::write_files_together(changes, replace);
        if (again.ok) w = again;
    }
    if (!w.ok) {
        if (w.not_restored.empty()) {
            // Every file is as it was. Should the mark stay on disk, the next start stores the
            // whole set from the working copies, which is whole too.
            if (std::string why; !mark(false, &why))
                PV_LOG("saves of the session put back, but library.json still marks them as being stored: %s", why.c_str());
        } else {
            // Still half stored: every save of the set keeps its lock and its mark, and its working
            // copy stays, so the next start finishes the set.
            std::lock_guard<std::mutex> lock(m_mutex);
            for (const std::string& id : ids)
                if (auto it = m_locks.find(id); it != m_locks.end()) it->second.waiting = true;
            out.waiting = true;
            PV_LOG("saves of the session left half stored: they finish storing at the next start");
        }
        for (int i : w.not_restored) out.not_restored.push_back(ids[(size_t)i]);
        if (!w.not_restored.empty()) touch();
        return fail(ids[(size_t)w.failed], w.error);
    }
    for (size_t i = 0; i < ids.size(); i++)
        PV_LOG("save '%s' changed by the session: stored (%zu bytes)", ids[i].c_str(), changes[i].data.size());
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const std::string& id : ids)
        if (auto it = m_saves.find(id); it != m_saves.end()) it->second.last_played = platform::timestamp_human();
    for (const std::string& id : ids)
        if (auto it = m_locks.find(id); it != m_locks.end()) it->second.storing = false;
    // The files are stored either way. A mark left on disk only makes the next start store the
    // same copies again.
    if (std::string why; !persist_locked(&why)) {
        out.metadata_pending = true;
        out.metadata_error = why;
        PV_LOG("saves of the session stored, but library.json not updated: %s", why.c_str());
    }
    touch();
    return out;
}

fs::path SaveLibrary::saves_folder() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_paths.saves();
}

bool SaveLibrary::move_saves(const fs::path& new_dir_in, const std::function<bool()>& store_choice, SavesMove* out,
                             std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    *out = SavesMove();
    auto fail = [&](const std::string& why) {
        if (err) *err = why;
        return false;
    };
    if (!m_locks.empty()) {
        out->busy = true;
        return fail("a game is using a save");
    }
    const fs::path old_dir = m_paths.saves();
    const fs::path new_dir = new_dir_in.lexically_normal();
    if (!new_dir.is_absolute()) return fail("not a full path: " + path_utf8(new_dir));
    std::error_code ec;
    fs::create_directories(new_dir, ec);
    if (!fs::is_directory(new_dir, ec)) return fail("cannot create " + path_utf8(new_dir));
    if (fs::is_directory(old_dir, ec) && fs::equivalent(old_dir, new_dir, ec)) {
        out->same_folder = true;
        return true;
    }

    std::set<std::string> names; // every save file name the library knows
    for (const auto& [id, rec] : m_saves)
        if (!rec.file.empty() && !own_folder_locked(rec)) names.insert(rec.file);

    struct Item {
        fs::path src, dst, staged, backup;
        bool has_src = false, placed = false, is_backup = false;
    };
    std::vector<Item> items;
    auto add_item = [&](const fs::path& rel, bool is_backup) {
        Item it;
        it.src = old_dir / rel;
        it.dst = new_dir / rel;
        it.staged = it.dst;
        it.staged += ".moving";
        it.has_src = fs::is_regular_file(it.src, ec);
        it.is_backup = is_backup;
        items.push_back(std::move(it));
    };
    for (const std::string& n : names) add_item(path_from_utf8(n), false);
    // The backups travel with the saves, so a moved folder keeps its history.
    const fs::path old_backups = old_dir / "backups";
    std::vector<fs::path> old_backup_dirs;
    if (fs::is_directory(old_backups, ec)) {
        for (auto e = fs::recursive_directory_iterator(old_backups, ec); !ec && e != fs::recursive_directory_iterator();
             e.increment(ec)) {
            std::error_code e2;
            if (e->is_directory(e2)) old_backup_dirs.push_back(e->path());
            else if (e->is_regular_file(e2)) add_item(fs::path("backups") / e->path().lexically_relative(old_backups), true);
        }
        ec.clear();
        old_backup_dirs.push_back(old_backups);
    }
    // Puts the new folder back as it was found: placed copies removed, backups renamed back.
    auto undo = [&]() {
        std::error_code e;
        for (Item& it : items) {
            if (it.placed) fs::remove(it.dst, e);
            fs::remove(it.staged, e);
            if (!it.backup.empty()) fs::rename(it.backup, it.dst, e);
        }
    };

    // 1. Copy each save next to its destination and check the copy.
    for (Item& it : items) {
        if (!it.has_src) continue;
        bool ok = false;
        std::vector<uint8_t> data = platform::read_bytes(it.src, &ok);
        std::string e;
        if (!ok) {
            undo();
            return fail("cannot read " + path_utf8(it.src));
        }
        if (!platform::write_file_atomic(it.staged, data.data(), data.size(), &e) ||
            platform::read_bytes(it.staged, &ok) != data || !ok) {
            undo();
            return fail("cannot write " + path_utf8(it.staged) + (e.empty() ? "" : " (" + e + ")"));
        }
    }
    // 2. Files already there with the same names become backups. Every one is
    //    renamed, even where we have no save to bring, so that afterwards the new
    //    folder holds exactly the saves the player had.
    const std::string stamp = platform::timestamp_compact();
    for (Item& it : items) {
        if (!fs::exists(it.dst, ec)) continue;
        const std::string stem = path_utf8(it.dst.stem()), ext = path_utf8(it.dst.extension());
        const fs::path dir = it.dst.parent_path();
        fs::path b = dir / path_from_utf8(stem + ".backup-" + stamp + ext);
        for (int k = 2; fs::exists(b, ec); k++)
            b = dir / path_from_utf8(stem + ".backup-" + stamp + "-" + std::to_string(k) + ext);
        fs::rename(it.dst, b, ec);
        if (ec) {
            undo();
            return fail("cannot rename " + path_utf8(it.dst) + " (" + ec.message() + ")");
        }
        it.backup = b;
    }
    // 3. The copies take their final names.
    for (Item& it : items) {
        if (!it.has_src) continue;
        fs::rename(it.staged, it.dst, ec);
        if (ec) {
            undo();
            return fail("cannot rename " + path_utf8(it.staged) + " (" + ec.message() + ")");
        }
        it.placed = true;
    }
    // 4. Switch over and record the choice; until that is stored the old folder stays in charge.
    const fs::path previous_choice = m_paths.saves_dir;
    m_paths.saves_dir = new_dir;
    if (store_choice && !store_choice()) {
        m_paths.saves_dir = previous_choice;
        undo();
        return fail("cannot store the new saves folder in config.json");
    }
    // 5. The originals go last.
    for (Item& it : items) {
        if (!it.has_src) continue;
        (it.is_backup ? out->moved_backups : out->moved)++;
        fs::remove(it.src, ec);
        if (ec) out->left_behind.push_back(it.src);
    }
    // Empty backup folders left in the old place go too, deepest first.
    std::sort(old_backup_dirs.begin(), old_backup_dirs.end(),
              [](const fs::path& a, const fs::path& b) { return a.native().size() > b.native().size(); });
    for (const fs::path& d : old_backup_dirs) fs::remove(d, ec); // only removes empty folders
    for (const Item& it : items)
        if (!it.backup.empty()) out->backups.push_back(it.backup);
    touch();
    PV_LOG("saves folder moved from %s to %s: %d save(s), %d backup file(s), %zu renamed",
           path_utf8(old_dir).c_str(), path_utf8(new_dir).c_str(), out->moved, out->moved_backups,
           out->backups.size());
    return true;
}

fs::path SaveLibrary::quarantine(const std::string& save_id, const std::string& instance_id, const fs::path& working,
                                 std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    return quarantine_locked(save_id, instance_id, working, err);
}

fs::path SaveLibrary::quarantine_locked(const std::string& save_id, const std::string& instance_id,
                                        const fs::path& working, std::string* err) {
    std::error_code ec;
    if (working.empty() || !fs::is_regular_file(working, ec)) return fs::path();
    fs::path dir = m_paths.quarantine() / path_from_utf8(instance_id + "-" + platform::timestamp_compact());
    for (int n = 2; fs::exists(dir, ec); n++)
        dir = m_paths.quarantine() /
              path_from_utf8(instance_id + "-" + platform::timestamp_compact() + "-" + std::to_string(n));
    fs::create_directories(dir, ec);
    // Record the game before moving the only copy. Runtime filenames need not be game ids.
    std::string note = "save=" + save_id + "\ninstance=" + instance_id + "\nquarantined=" +
                       platform::timestamp_human() + "\n";
    // A save played linked stays marked, even if its record is gone by the time the copy comes back.
    if (auto it = m_saves.find(save_id); it != m_saves.end() && it->second.linked) note += "linked=1\n";
    if (!platform::write_text_atomic(dir / "INFO.txt", note, err)) return {};
    fs::path dst = dir / working.filename();
    // A Nintendo 64 game's .srm is set aside in the library's form, so it can be kept as a save.
    std::string game = save_id;
    if (auto it = m_saves.find(save_id); it != m_saves.end()) game = it->second.game_id;
    if (srm_working_copy(game, working)) {
        bool ok = false;
        std::vector<uint8_t> data = platform::read_bytes(working, &ok);
        if (ok && data.size() == n64::kSrmSize) {
            library_form(game, &data);
            dst = dir / path_from_utf8(game + ".sav");
            if (!platform::write_file_atomic(dst, data.data(), data.size(), err)) return fs::path();
            fs::remove(working, ec);
            if (ec) PV_LOG("set aside %s as %s, but the copy stays: %s", path_utf8(working).c_str(), path_utf8(dst).c_str(),
                           ec.message().c_str());
            touch();
            return dst;
        }
        // Not the core's size: kept as it is, under its own name.
        PV_LOG("%s has %zu bytes, not the core's %zu: set aside as it is", path_utf8(working).c_str(), data.size(),
               n64::kSrmSize);
    }
    // A staged Gen 2 cartridge is set aside under its game's name: a whole one with the library's
    // clock block, as a save that can be kept; anything else as it is, named for what it is.
    if (auto it = m_saves.find(save_id); it != m_saves.end() && game_has_clock(game) && n64::staged_cart(working)) {
        bool ok = false;
        std::vector<uint8_t> data = platform::read_bytes(working, &ok);
        if (ok) {
            std::string why;
            const bool whole = whole_cartridge(game, data);
            if (whole && keep_library_block(game, working, canonical_locked(it->second), &data, &why)) {
                dst = dir / path_from_utf8(game + ".sav");
            } else {
                dst = dir / path_from_utf8(game + (whole ? "-sram-only.sav" : "-damaged.sav"));
                PV_LOG("%s set aside as %s: %s", path_utf8(working).c_str(), path_utf8(dst.filename()).c_str(),
                       whole ? why.c_str() : ("no whole save of " + game + " (" + std::to_string(data.size()) + " bytes)").c_str());
            }
            if (!platform::write_file_atomic(dst, data.data(), data.size(), err)) return fs::path();
            fs::remove(working, ec);
            if (ec) PV_LOG("set aside %s, but the copy stays: %s", path_utf8(working).c_str(), ec.message().c_str());
            touch();
            return dst;
        }
    }
    fs::rename(working, dst, ec);
    if (ec) {
        // Different volume or locked file: copy, then leave the original in place.
        ec.clear();
        fs::copy_file(working, dst, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            if (err) *err = "cannot quarantine " + path_utf8(working) + ": " + ec.message();
            return fs::path();
        }
    }
    // The clock goes with its save; a failure here leaves the save quarantined anyway.
    const fs::path rtc = rtc_companion(working);
    if (fs::is_regular_file(rtc, ec)) {
        const fs::path rtc_dst = dir / rtc.filename();
        fs::rename(rtc, rtc_dst, ec);
        if (ec) {
            ec.clear();
            fs::copy_file(rtc, rtc_dst, fs::copy_options::overwrite_existing, ec);
        }
    }
    touch();
    return dst;
}

// ---------------------------------------------------------------------------
// many saves per game
// ---------------------------------------------------------------------------

namespace {

// "<gameId>" sorts first, then "<gameId>-2", "<gameId>-3"... by number.
long id_number(const std::string& id, const std::string& game_id) {
    if (id == game_id) return 1;
    if (id.size() > game_id.size() + 1 && id.compare(0, game_id.size(), game_id) == 0 && id[game_id.size()] == '-') {
        const std::string n = id.substr(game_id.size() + 1);
        if (!n.empty() && n.size() < 9 && std::all_of(n.begin(), n.end(), [](char c) { return c >= '0' && c <= '9'; }))
            return std::stol(n);
    }
    return 1L << 30;
}

void sort_saves(std::vector<SaveRecord>& v) {
    std::sort(v.begin(), v.end(), [](const SaveRecord& a, const SaveRecord& b) {
        const long na = id_number(a.id, a.game_id), nb = id_number(b.id, b.game_id);
        return na != nb ? na < nb : a.id < b.id;
    });
}

// A backup file name: "YYYYMMDD-HHMMSS.sav" or "YYYYMMDD-HHMMSS-<k>.sav".
struct BackupName {
    std::string stamp;
    int k = 1;
    bool operator<(const BackupName& o) const { return stamp != o.stamp ? stamp < o.stamp : k < o.k; }
};

bool parse_backup_name(const std::string& name, BackupName* out) {
    auto digits = [](const std::string& s, size_t from, size_t n) {
        if (s.size() < from + n) return false;
        for (size_t i = from; i < from + n; i++)
            if (s[i] < '0' || s[i] > '9') return false;
        return true;
    };
    if (name.size() < 19 || name.compare(name.size() - 4, 4, ".sav") != 0) return false;
    if (!digits(name, 0, 8) || name[8] != '-' || !digits(name, 9, 6)) return false;
    const std::string rest = name.substr(15, name.size() - 4 - 15);
    out->stamp = name.substr(0, 15);
    out->k = 1;
    if (rest.empty()) return true;
    if (rest[0] != '-' || rest.size() < 2 || rest.size() > 6 || !digits(rest, 1, rest.size() - 1)) return false;
    out->k = std::stoi(rest.substr(1));
    return out->k >= 2;
}

std::string backup_file_name(const BackupName& b) {
    return b.stamp + (b.k > 1 ? "-" + std::to_string(b.k) : std::string()) + ".sav";
}

struct BackupFile {
    BackupName name;
    fs::path path;
};

// Backups in `dir`, oldest first. Files that do not look like backups are left alone.
std::vector<BackupFile> scan_backups(const fs::path& dir) {
    std::vector<BackupFile> out;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return out;
    for (auto e = fs::directory_iterator(dir, ec); !ec && e != fs::directory_iterator(); e.increment(ec)) {
        std::error_code e2;
        if (!e->is_regular_file(e2)) continue;
        BackupFile b;
        if (!parse_backup_name(path_utf8(e->path().filename()), &b.name)) continue;
        b.path = e->path();
        out.push_back(std::move(b));
    }
    std::sort(out.begin(), out.end(), [](const BackupFile& a, const BackupFile& b) { return a.name < b.name; });
    return out;
}

std::string human_stamp(const std::string& s) { // "YYYYMMDD-HHMMSS" -> "YYYY-MM-DD HH:MM:SS"
    if (s.size() != 15) return s;
    return s.substr(0, 4) + "-" + s.substr(4, 2) + "-" + s.substr(6, 2) + " " + s.substr(9, 2) + ":" +
           s.substr(11, 2) + ":" + s.substr(13, 2);
}

// The set-aside copy in a quarantine folder: the .sav file, else any file but INFO.txt.
fs::path set_aside_file(const fs::path& dir) {
    fs::path any;
    std::error_code ec;
    for (auto f = fs::directory_iterator(dir, ec); !ec && f != fs::directory_iterator(); f.increment(ec)) {
        std::error_code e3;
        if (!f->is_regular_file(e3) || f->path().filename() == "INFO.txt") continue;
        if (f->path().extension() == ".sav" || f->path().extension() == ".srm") return f->path();
        if (any.empty() || f->path() < any) any = f->path();
    }
    return any;
}

std::string info_value(const std::string& text, const std::string& key) {
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.compare(0, key.size() + 1, key + "=") == 0) return line.substr(key.size() + 1);
        pos = end + 1;
    }
    return std::string();
}

} // namespace

SaveSummary SaveLibrary::summarize(const std::string& save_id) const {
    const fs::path p = canonical_path(save_id);
    return p.empty() ? SaveSummary() : summarize_file(p);
}

SaveSummary summarize_file(const fs::path& p) {
    SaveSummary s;
    std::error_code ec;
    if (p.empty() || !fs::is_regular_file(p, ec) || fs::file_size(p, ec) == 0) return s;
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(p, &ok);
    if (!ok || data.empty()) return s;
    return summarize_bytes(std::move(data));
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
    std::vector<uint8_t> sram, block;
    if (!gen2::split(data, &sram, &block)) sram = std::move(data);
    // Nothing saved yet: blank RAM, or a game that was played but never saved.
    if (format == SaveFormat::Unknown && (gen1::is_blank(sram) || gen2::never_saved(sram))) return s;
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

std::vector<SaveRecord> SaveLibrary::saves_for_game(const std::string& game_id) const {
    if (has_own_save(game_id)) return {};
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<SaveRecord> out;
    for (const auto& [id, r] : m_saves)
        if (r.game_id == game_id && !r.deleted && !own_folder_locked(r)) out.push_back(r);
    sort_saves(out);
    return out;
}

std::vector<SaveRecord> SaveLibrary::deleted_saves(const std::string& game_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<SaveRecord> out;
    for (const auto& [id, r] : m_saves)
        if (r.game_id == game_id && r.deleted && !scan_backups(backups_dir_locked(id)).empty()) out.push_back(r);
    sort_saves(out);
    return out;
}

fs::path SaveLibrary::backups_dir(const std::string& save_id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return backups_dir_locked(save_id);
}

fs::path SaveLibrary::backups_dir_locked(const std::string& save_id) const {
    auto it = m_saves.find(save_id);
    if (it != m_saves.end() && own_folder_locked(it->second)) return m_paths.gamedata(it->second.game_id) / "backups";
    return m_paths.saves() / "backups" / path_from_utf8(save_id);
}

std::string SaveLibrary::next_id_locked(const std::string& game_id) const {
    std::error_code ec;
    for (int n = 2;; n++) {
        const std::string id = game_id + "-" + std::to_string(n);
        if (m_saves.count(id)) continue;
        // Never reuse a name that still has a file or backups on disk.
        if (fs::exists(m_paths.saves() / path_from_utf8(id + ".sav"), ec)) continue;
        if (fs::exists(backups_dir_locked(id), ec)) continue;
        return id;
    }
}

bool SaveLibrary::in_cartridge_locked(const std::string& save_id) const {
    for (const auto& kv : m_cartridges)
        if (kv.second == save_id) return true;
    return false;
}

SaveEdit SaveLibrary::add_save_locked(const std::string& game_id, const std::vector<uint8_t>* data,
                                      const std::string& imported_from, bool into_cartridge, std::string* new_id,
                                      std::string* err, bool linked) {
    if (has_own_save(game_id)) {
        if (err) *err = game_id + " has one save of its own";
        return SaveEdit::WrongGame;
    }
    if (into_cartridge) {
        auto cur = m_cartridges.find(game_id);
        if (cur != m_cartridges.end() && m_locks.count(cur->second)) return SaveEdit::Locked;
    }
    SaveRecord r;
    r.id = next_id_locked(game_id);
    r.game_id = game_id;
    r.file = r.id + ".sav";
    r.layout = layout_of_game(game_id);
    r.created = platform::timestamp_human();
    r.imported_from = imported_from;
    r.linked = linked;
    if (data && !platform::write_file_atomic(canonical_locked(r), data->data(), data->size(), err))
        return SaveEdit::WriteFailed;
    const auto prev_cart = m_cartridges.find(game_id);
    const std::string prev = prev_cart != m_cartridges.end() ? prev_cart->second : std::string();
    m_saves[r.id] = r;
    if (into_cartridge) m_cartridges[game_id] = r.id;
    if (!persist_locked(err)) {
        // Put everything back: the new file goes, the cartridge keeps its save.
        m_saves.erase(r.id);
        if (into_cartridge) {
            if (prev.empty()) m_cartridges.erase(game_id);
            else m_cartridges[game_id] = prev;
        }
        std::error_code ec;
        if (data) fs::remove(canonical_locked(r), ec);
        return SaveEdit::WriteFailed;
    }
    touch();
    if (new_id) *new_id = r.id;
    PV_LOG("new save '%s' for %s%s%s", r.id.c_str(), game_id.c_str(),
           imported_from.empty() ? "" : (" imported from " + imported_from).c_str(),
           into_cartridge ? ", now in the cartridge" : "");
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::create_save(const std::string& game_id, std::string* new_id, std::string* err) {
    if (refuse_missing_game(game_id, err)) return SaveEdit::WrongGame;
    std::lock_guard<std::mutex> lock(m_mutex);
    return add_save_locked(game_id, nullptr, "", true, new_id, err);
}

SaveEdit SaveLibrary::create_loose_save(const std::string& game_id, std::string* new_id, std::string* err) {
    if (refuse_missing_game(game_id, err)) return SaveEdit::WrongGame;
    std::lock_guard<std::mutex> lock(m_mutex);
    return add_save_locked(game_id, nullptr, "", false, new_id, err);
}

SaveEdit SaveLibrary::discard_new_save(const std::string& save_id, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end() || it->second.deleted) return SaveEdit::NoSuchSave;
    if (m_locks.count(save_id)) return SaveEdit::Locked;
    if (in_cartridge_locked(save_id)) return SaveEdit::InCartridge;
    const fs::path p = canonical_locked(it->second);
    std::error_code ec;
    const bool has_bytes = fs::is_regular_file(p, ec) && fs::file_size(p, ec) > 0;
    if (has_bytes || !scan_backups(backups_dir_locked(save_id)).empty()) {
        if (err) *err = save_id + " has data now";
        return SaveEdit::WrongGame;
    }
    const SaveRecord keep = it->second;
    m_saves.erase(it);
    if (!persist_locked(err)) {
        m_saves[save_id] = keep;
        return SaveEdit::WriteFailed;
    }
    touch();
    fs::remove(p, ec);
    PV_LOG("save '%s' taken back: it never ran", save_id.c_str());
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::import_save(const std::string& game_id, const fs::path& file, std::string* new_id,
                                  std::string* err) {
    if (refuse_missing_game(game_id, err)) return SaveEdit::WrongGame;
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) {
        if (err) *err = "cannot read " + path_utf8(file);
        return SaveEdit::Unreadable;
    }
    const auto size = fs::file_size(file, ec);
    if (ec) {
        if (err) *err = "cannot read " + path_utf8(file);
        return SaveEdit::Unreadable;
    }
    // Checked before reading: a wrong file may be huge.
    // The sizes of the game's own kind of save: a Game Boy one, or a Game Boy Advance one.
    const bool gen3_size = gen3_game(game_id) && (size == gen3::kFlashSize || size == gen3::kFlashSize + gen3::kClockFooterSize);
    if (gen3_game(game_id) ? !gen3_size
                           : size != gen2::kSramSize && size != gen2::kSramSize + gen2::kShortClockBlockSize &&
                                 size != gen2::kSramSize + gen2::kClockBlockSize) {
        if (err) *err = std::to_string(size) + " bytes, not the size of a save of this game";
        return SaveEdit::WrongSize;
    }
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(file, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(file);
        return SaveEdit::Unreadable;
    }
    const SaveFormat format = detect_format(data);
    if (format == SaveFormat::Unknown) {
        if (err) *err = "checksum mismatch";
        return SaveEdit::BadChecksum;
    }
    if (format != format_for_game(game_id)) {
        if (err) *err = "not a " + game_id + " save";
        return SaveEdit::WrongGame;
    }
    std::vector<uint8_t> sram, block;
    if (gen3_size) {
        // A Game Boy Advance save: the flash, and mGBA's clock footer only for a game with a clock.
        if (!gen3::split(data, &sram, &block)) return SaveEdit::WrongSize;
        // A clock that cannot be read is left out, as is any clock for a game without one.
        if (!block.empty() && gen3_has_clock(game_id) && !gen3::read_footer(block, nullptr)) {
            PV_LOG("import %s: the clock after the save cannot be read, imported without it", path_utf8(file.filename()).c_str());
            block.clear();
        }
        if (!gen3_has_clock(game_id)) block.clear();
        data = std::move(sram);
        data.insert(data.end(), block.begin(), block.end());
        std::lock_guard<std::mutex> lock(m_mutex);
        return add_save_locked(game_id, &data, path_utf8(file.filename()), true, new_id, err);
    }
    if (!gen2::split(data, &sram, &block) || (format == SaveFormat::Gen1 && !block.empty())) {
        if (err) *err = std::to_string(data.size()) + " bytes, expected " + std::to_string(gen1::kSramSize);
        return SaveEdit::WrongSize;
    }
    data = std::move(sram);
    data.insert(data.end(), block.begin(), block.end()); // a 44-byte block is now 48
    std::lock_guard<std::mutex> lock(m_mutex);
    return add_save_locked(game_id, &data, path_utf8(file.filename()), true, new_id, err);
}

SaveEdit SaveLibrary::import_own_save(const std::string& game_id, const fs::path& file, const std::vector<std::string>& disc_ids,
                                      std::string* err, fs::path* backup) {
    if (backup) backup->clear();
    if (refuse_missing_game(game_id, err)) return SaveEdit::WrongGame;
    if (format_for_game(game_id) != SaveFormat::GameCube) {
        if (err) *err = game_id + " has no memory card file";
        return SaveEdit::WrongGame;
    }
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) {
        if (err) *err = "cannot read " + path_utf8(file);
        return SaveEdit::Unreadable;
    }
    const auto size = fs::file_size(file, ec);
    if (ec) {
        if (err) *err = "cannot read " + path_utf8(file);
        return SaveEdit::Unreadable;
    }
    // Checked before reading: a wrong file may be huge.
    if (!gci_size_ok((size_t)size)) {
        if (err) *err = std::to_string(size) + " bytes: no GameCube memory card file";
        return SaveEdit::WrongSize;
    }
    bool ok = false;
    const std::vector<uint8_t> data = platform::read_bytes(file, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(file);
        return SaveEdit::Unreadable;
    }
    if (!gci_blocks_ok(data)) {
        if (err) *err = "its block count does not match its length";
        return SaveEdit::WrongSize;
    }
    const std::string code((const char*)data.data(), 4), maker((const char*)data.data() + 4, 2);
    const bool fits = std::any_of(disc_ids.begin(), disc_ids.end(), [&](const std::string& d) {
        return d.size() == 6 && d.substr(0, 4) == code && d.substr(4, 2) == maker;
    });
    if (!fits) {
        if (err) *err = "the file is of game " + code + maker + ", not of this disc";
        return SaveEdit::WrongGame;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    auto cart = m_cartridges.find(game_id);
    if (cart == m_cartridges.end()) {
        if (err) *err = game_id + " is not on the shelf";
        return SaveEdit::NoSuchSave;
    }
    const std::string save_id = cart->second;
    auto it = m_saves.find(save_id);
    if (it == m_saves.end()) return SaveEdit::NoSuchSave;
    if (m_locks.count(save_id)) return SaveEdit::Locked;
    const fs::path p = canonical_locked(it->second);
    // The bytes it had become its newest backup first, so the import can be undone from Backups.
    std::vector<uint8_t> old;
    bool had = false;
    fs::path made_backup;
    if (fs::is_regular_file(p, ec)) {
        old = platform::read_bytes(p, &ok);
        if (!ok) {
            if (err) *err = "cannot read " + path_utf8(p);
            return SaveEdit::Unreadable;
        }
        had = true;
        if (!old.empty()) {
            if (!backup_bytes_locked(save_id, old, err)) return SaveEdit::WriteFailed;
            const std::vector<BackupFile> have = scan_backups(backups_dir_locked(save_id));
            if (!have.empty()) made_backup = have.back().path;
        }
    }
    if (!platform::write_file_atomic(p, data.data(), data.size(), err)) return SaveEdit::WriteFailed;
    const std::string before = it->second.imported_from;
    it->second.imported_from = path_utf8(file.filename());
    if (!persist_locked(err)) {
        // Nothing changes: the file it had back in place, the backup made for it taken away.
        it->second.imported_from = before;
        std::string undo;
        if (had) platform::write_file_atomic(p, old.data(), old.size(), &undo);
        else fs::remove(p, ec);
        if (!made_backup.empty()) fs::remove(made_backup, ec);
        PV_LOG("import of a memory card file into %s undone: the library could not be written (%s)", game_id.c_str(),
               err ? err->c_str() : "");
        return SaveEdit::WriteFailed;
    }
    if (backup) *backup = made_backup;
    touch();
    PV_LOG("memory card file of %s imported from %s (%zu bytes)", game_id.c_str(), path_utf8(file).c_str(), data.size());
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::export_save(const std::string& save_id, const fs::path& dest, std::string* err) {
    const fs::path p = canonical_path(save_id);
    if (p.empty()) return SaveEdit::NoSuchSave;
    if (const auto rec = record(save_id); rec && refuse_missing_game(rec->game_id, err)) return SaveEdit::WrongGame;
    std::error_code ec;
    if (!fs::is_regular_file(p, ec) || fs::file_size(p, ec) == 0) return SaveEdit::NoData;
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(p, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(p);
        return SaveEdit::Unreadable;
    }
    // A Game Boy Advance save goes out as the plain flash, which every emulator and save tool reads.
    if (const auto rec = record(save_id); rec && gen3_game(rec->game_id)) {
        std::vector<uint8_t> flash, footer;
        if (!gen3::split(data, &flash, &footer)) {
            if (err) *err = path_utf8(p) + " is no Game Boy Advance save";
            return SaveEdit::Unreadable;
        }
        data = std::move(flash);
    }
    if (!platform::write_file_atomic(dest, data.data(), data.size(), err)) return SaveEdit::WriteFailed;
    PV_LOG("save '%s' exported to %s", save_id.c_str(), path_utf8(dest).c_str());
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::swap(const std::string& game_id, const std::string& save_id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end() || it->second.deleted) return SaveEdit::NoSuchSave;
    if (it->second.game_id != game_id) return SaveEdit::WrongGame;
    auto cur = m_cartridges.find(game_id);
    if (m_locks.count(save_id) || (cur != m_cartridges.end() && m_locks.count(cur->second))) return SaveEdit::Locked;
    if (cur != m_cartridges.end() && cur->second == save_id) return SaveEdit::Ok;
    const std::string prev = cur != m_cartridges.end() ? cur->second : std::string();
    m_cartridges[game_id] = save_id;
    if (!persist_locked()) {
        if (prev.empty()) m_cartridges.erase(game_id);
        else m_cartridges[game_id] = prev;
        return SaveEdit::WriteFailed;
    }
    touch();
    PV_LOG("cartridge %s now holds save '%s'", game_id.c_str(), save_id.c_str());
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::delete_save(const std::string& save_id, std::string* err, fs::path* backup) {
    if (backup) backup->clear();
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end() || it->second.deleted) return SaveEdit::NoSuchSave;
    if (refuse_missing_game(it->second.game_id, err)) return SaveEdit::WrongGame;
    if (m_locks.count(save_id)) return SaveEdit::Locked;
    if (in_cartridge_locked(save_id)) return SaveEdit::InCartridge;
    const fs::path p = canonical_locked(it->second);
    std::error_code ec;
    if (fs::is_regular_file(p, ec)) {
        bool ok = false;
        std::vector<uint8_t> data = platform::read_bytes(p, &ok);
        if (!ok) {
            if (err) *err = "cannot read " + path_utf8(p);
            return SaveEdit::Unreadable;
        }
        // Its current bytes become its newest backup before the file goes.
        if (!data.empty()) {
            if (!backup_bytes_locked(save_id, data, err)) return SaveEdit::WriteFailed;
            const std::vector<BackupFile> have = scan_backups(backups_dir_locked(save_id));
            if (backup && !have.empty()) *backup = have.back().path; // the newest holds these bytes now
        }
    }
    // Recorded as deleted first; the file goes only once that is stored.
    it->second.deleted = true;
    it->second.deleted_at = platform::timestamp_human();
    if (!persist_locked(err)) {
        it->second.deleted = false;
        it->second.deleted_at.clear();
        return SaveEdit::WriteFailed;
    }
    touch();
    fs::remove(p, ec);
    if (ec) PV_LOG("save '%s' deleted, but %s could not be removed: %s", save_id.c_str(), path_utf8(p).c_str(),
                   ec.message().c_str());
    PV_LOG("save '%s' deleted; its backups stay in %s", save_id.c_str(), path_utf8(backups_dir_locked(save_id)).c_str());
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::undelete(const std::string& save_id, const fs::path& backup, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end() || !it->second.deleted) return SaveEdit::NoSuchSave;
    if (refuse_missing_game(it->second.game_id, err)) return SaveEdit::WrongGame;
    const fs::path p = canonical_locked(it->second);
    std::error_code ec;
    bool wrote = false;
    // A save that had no data left no backup: it comes back empty.
    if (!backup.empty()) {
        bool ok = false;
        const std::vector<uint8_t> data = platform::read_bytes(backup, &ok);
        if (!ok || data.empty()) {
            if (err) *err = "cannot read " + path_utf8(backup);
            return SaveEdit::Unreadable;
        }
        if (fs::exists(p, ec)) {
            if (err) *err = path_utf8(p) + " is there already";
            return SaveEdit::WriteFailed;
        }
        if (!platform::write_file_atomic(p, data.data(), data.size(), err)) return SaveEdit::WriteFailed;
        wrote = true;
    }
    const std::string when = it->second.deleted_at;
    it->second.deleted = false;
    it->second.deleted_at.clear();
    if (!persist_locked(err)) {
        it->second.deleted = true;
        it->second.deleted_at = when;
        if (wrote) fs::remove(p, ec); // as it was: deleted, with no file
        return SaveEdit::WriteFailed;
    }
    touch();
    PV_LOG("save '%s' brought back%s", save_id.c_str(), backup.empty() ? " (no data)" : "");
    return SaveEdit::Ok;
}

bool SaveLibrary::swap_undoable(const std::string& game_id, const std::string& named, const std::string& previous) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto cur = m_cartridges.find(game_id);
    if (cur == m_cartridges.end() || cur->second != named) return false;
    const auto prev = m_saves.find(previous);
    return prev != m_saves.end() && !prev->second.deleted && prev->second.game_id == game_id;
}

// ---------------------------------------------------------------------------
// backups
// ---------------------------------------------------------------------------

bool SaveLibrary::backup_bytes_locked(const std::string& save_id, const std::vector<uint8_t>& data, std::string* err) {
    const fs::path dir = backups_dir_locked(save_id);
    std::vector<BackupFile> have = scan_backups(dir);
    if (!have.empty()) {
        bool ok = false;
        const std::vector<uint8_t> newest = platform::read_bytes(have.back().path, &ok);
        if (ok && newest == data) return true; // already the newest backup
        // Only the clock ticked: bring the newest backup up to date instead of
        // adding one, so sessions without a save don't push out older progress.
        std::vector<uint8_t> a, b, old_clock, clock;
        if (ok && gen2::split(newest, &a, &old_clock) && gen2::split(data, &b, &clock) && a == b)
            return clock.empty() || platform::write_file_atomic(have.back().path, data.data(), data.size(), err);
        if (ok && gen3::split(newest, &a, &old_clock) && gen3::split(data, &b, &clock) && a == b)
            return clock.empty() || platform::write_file_atomic(have.back().path, data.data(), data.size(), err);
    }
    // Name it after the time, and always after the newest one, even within the
    // same second or if the clock went back.
    BackupName name{platform::timestamp_compact(), 1};
    if (!have.empty() && !(have.back().name < name)) name = BackupName{have.back().name.stamp, have.back().name.k + 1};
    const fs::path target = dir / path_from_utf8(backup_file_name(name));
    if (!platform::write_file_atomic(target, data.data(), data.size(), err)) return false;
    have.push_back(BackupFile{name, target});
    std::error_code ec;
    while ((int)have.size() > kBackupsKept) {
        fs::remove(have.front().path, ec);
        if (ec) PV_LOG("cannot drop old backup %s: %s", path_utf8(have.front().path).c_str(), ec.message().c_str());
        have.erase(have.begin());
    }
    touch();
    return true;
}

bool SaveLibrary::backup_before_session(const std::string& save_id, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end()) {
        if (err) *err = "no save record '" + save_id + "'";
        return false;
    }
    const fs::path p = canonical_locked(it->second);
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) return true; // nothing yet: the game starts fresh
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(p, &ok);
    if (!ok) {
        if (err) *err = "cannot read " + path_utf8(p);
        return false;
    }
    if (!check_size(it->second, p, data.size(), err)) return false; // it would push out a good one
    if (data.empty()) return true;
    return backup_bytes_locked(save_id, data, err);
}

std::vector<BackupInfo> SaveLibrary::list_backups(const std::string& save_id) const {
    std::vector<BackupFile> files;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        files = scan_backups(backups_dir_locked(save_id));
    }
    std::vector<BackupInfo> out;
    for (auto it = files.rbegin(); it != files.rend(); ++it) out.push_back(BackupInfo{it->path, human_stamp(it->name.stamp)});
    return out;
}

SaveEdit SaveLibrary::restore_backup(const std::string& save_id, const fs::path& backup, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end() || it->second.deleted) return SaveEdit::NoSuchSave;
    if (refuse_missing_game(it->second.game_id, err)) return SaveEdit::WrongGame;
    if (m_locks.count(save_id)) return SaveEdit::Locked;
    // Read the backup first: backing up the current save may drop the oldest one.
    bool ok = false;
    std::vector<uint8_t> restored = platform::read_bytes(backup, &ok);
    if (!ok || restored.empty()) {
        if (err) *err = "cannot read " + path_utf8(backup);
        return SaveEdit::Unreadable;
    }
    // Only a save of this game's size goes back, and for a Game Boy Advance game only a whole one
    // (its own clock kept, none for a game without one).
    if (!check_size(it->second, backup, restored.size(), err)) return SaveEdit::WrongSize;
    if (gen3_game(it->second.game_id)) {
        std::vector<uint8_t> flash, footer;
        gen3::split(restored, &flash, &footer);
        if (gen3::never_saved(flash) || gen3::detect(flash) == gen3::Layout::None) {
            if (err) *err = path_utf8(backup) + " is no whole save";
            return SaveEdit::BadChecksum;
        }
        if (!gen3_has_clock(it->second.game_id)) restored = std::move(flash);
    }
    const fs::path p = canonical_locked(it->second);
    std::error_code ec;
    if (fs::is_regular_file(p, ec)) {
        std::vector<uint8_t> current = platform::read_bytes(p, &ok);
        if (!ok) {
            if (err) *err = "cannot read " + path_utf8(p);
            return SaveEdit::Unreadable;
        }
        // So the restore can itself be undone.
        if (!current.empty() && !backup_bytes_locked(save_id, current, err)) return SaveEdit::WriteFailed;
        // A backup from before the clock was part of the save: the cartridge keeps its clock.
        std::vector<uint8_t> sram, block, clock;
        if (game_has_clock(it->second.game_id) && gen2::split(restored, &sram, &block) && block.empty() &&
            gen2::split(current, &sram, &clock))
            restored.insert(restored.end(), clock.begin(), clock.end());
        if (gen3_has_clock(it->second.game_id) && gen3::split(restored, &sram, &block) && block.empty() &&
            gen3::split(current, &sram, &clock))
            restored.insert(restored.end(), clock.begin(), clock.end());
    }
    if (!platform::write_file_atomic(p, restored.data(), restored.size(), err)) return SaveEdit::WriteFailed;
    touch();
    PV_LOG("save '%s' restored from %s", save_id.c_str(), path_utf8(backup).c_str());
    return SaveEdit::Ok;
}

SaveEdit SaveLibrary::restore_deleted(const std::string& save_id, const fs::path& backup, std::string* new_id,
                                      std::string* err) {
    bool ok = false;
    std::vector<uint8_t> data = platform::read_bytes(backup, &ok);
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end()) return SaveEdit::NoSuchSave;
    if (!ok || data.empty()) {
        if (err) *err = "cannot read " + path_utf8(backup);
        return SaveEdit::Unreadable;
    }
    return add_save_locked(it->second.game_id, &data, "", false, new_id, err, it->second.linked);
}

bool SaveLibrary::mark_linked(const std::string& save_id, std::string* err) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_saves.find(save_id);
    if (it == m_saves.end()) {
        if (err) *err = "no save '" + save_id + "'";
        return false;
    }
    if (it->second.linked) return true;
    it->second.linked = true;
    if (!persist_locked(err)) {
        it->second.linked = false;
        return false;
    }
    touch();
    PV_LOG("save '%s' marked as played linked", save_id.c_str());
    return true;
}

// ---------------------------------------------------------------------------
// set-aside copies
// ---------------------------------------------------------------------------

std::vector<QuarantinedCopy> SaveLibrary::list_quarantined(const std::string& game_id) const {
    std::vector<QuarantinedCopy> out;
    std::error_code ec;
    const fs::path root = m_paths.quarantine();
    if (!fs::is_directory(root, ec)) return out;
    for (auto e = fs::directory_iterator(root, ec); !ec && e != fs::directory_iterator(); e.increment(ec)) {
        std::error_code e2;
        if (!e->is_directory(e2)) continue;
        QuarantinedCopy q;
        q.dir = e->path();
        const std::string info = platform::read_text(q.dir / "INFO.txt");
        q.save_id = info_value(info, "save");
        q.when = info_value(info, "quarantined");
        q.file = set_aside_file(q.dir);
        if (q.file.empty()) continue;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            auto r = m_saves.find(q.save_id);
            // The working copy is named <gameId>.sav: the fallback when the record is gone.
            q.game_id = r != m_saves.end() ? r->second.game_id : path_utf8(q.file.stem());
        }
        if (q.game_id == game_id) out.push_back(std::move(q));
    }
    std::sort(out.begin(), out.end(), [](const QuarantinedCopy& a, const QuarantinedCopy& b) {
        return a.when != b.when ? a.when > b.when : a.dir > b.dir;
    });
    return out;
}

SaveEdit SaveLibrary::recover_quarantined(const fs::path& dir, std::string* new_id, std::string* err) {
    std::error_code ec;
    QuarantinedCopy q;
    q.file = set_aside_file(dir);
    bool ok = false;
    std::vector<uint8_t> data;
    if (!q.file.empty()) data = platform::read_bytes(q.file, &ok);
    if (!ok || data.empty()) {
        if (err) *err = "cannot read the set-aside copy in " + path_utf8(dir);
        return SaveEdit::Unreadable;
    }
    const std::string info = platform::read_text(dir / "INFO.txt");
    const std::string save_id = info_value(info, "save");
    const bool info_linked = info_value(info, "linked") == "1";
    SaveEdit r;
    std::string id;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto rec = m_saves.find(save_id);
        const std::string game_id = rec != m_saves.end() ? rec->second.game_id : path_utf8(q.file.stem());
        // A Game Boy Advance copy only as a whole save, its clock that of now; an erased flash is none.
        // The clock set aside with any other copy comes back with it.
        if (gen3_game(game_id)) {
            if (!gen3_library_form(game_id, q.file, unix_now(), &data, err)) return SaveEdit::BadChecksum;
        } else if (std::string clock_err; !append_clock(game_id, q.file, unix_now(), &data, &clock_err)) {
            PV_LOG("set-aside copy %s recovered without its clock: %s", path_utf8(dir).c_str(), clock_err.c_str());
        }
        r = add_save_locked(game_id, &data, "", false, &id, err, info_linked || (rec != m_saves.end() && rec->second.linked));
    }
    if (r != SaveEdit::Ok) return r;
    if (new_id) *new_id = id;
    fs::remove_all(dir, ec);
    if (ec) PV_LOG("recovered copy kept, but %s could not be removed: %s", path_utf8(dir).c_str(), ec.message().c_str());
    touch();
    return SaveEdit::Ok;
}

bool SaveLibrary::persist_locked(std::string* err) {
    Json j = Json::object();
    j.set("version", 1);
    Json installed = Json::array();
    for (const std::string& id : m_installed) {
        Json g = Json::object();
        g.set("id", id);
        installed.push_back(g);
    }
    j.set("installed", installed);
    if (!m_rom_folder.empty()) {
        Json scan = Json::object();
        scan.set("folder", m_rom_folder);
        scan.set("version", kRomScanVersion);
        Json files = Json::array();
        for (const RomEntry& e : m_rom_files) {
            Json f = Json::object();
            f.set("path", e.path);
            f.set("size", (double)e.size);
            f.set("mtime", e.mtime);
            if (!e.game_id.empty()) f.set("gameId", e.game_id);
            if (!e.inner.empty()) f.set("inner", e.inner);
            if (!e.sha1.empty()) f.set("sha1", e.sha1);
            if (!e.like.empty()) f.set("like", e.like);
            if (!e.like_detail.empty()) f.set("likeDetail", e.like_detail);
            if (!e.problem.empty()) f.set("problem", e.problem);
            if (!e.disc_id.empty()) f.set("discId", e.disc_id);
            if (e.disc_revision >= 0) f.set("discRevision", e.disc_revision);
            if (!e.ra_hash.empty()) f.set("raHash", e.ra_hash);
            if (e.bios) f.set("bios", true);
            if (!e.not_game.empty()) f.set("notGame", e.not_game);
            if (!e.not_game_label.empty()) f.set("notGameLabel", e.not_game_label);
            files.push_back(f);
        }
        scan.set("files", files);
        j.set("romScan", scan);
    }
    Json saves = Json::array();
    for (const auto& kv : m_saves) {
        Json s = Json::object();
        s.set("id", kv.second.id);
        s.set("gameId", kv.second.game_id);
        s.set("file", kv.second.file);
        s.set("lastPlayed", kv.second.last_played);
        if (!kv.second.created.empty()) s.set("created", kv.second.created);
        if (!kv.second.imported_from.empty()) s.set("importedFrom", kv.second.imported_from);
        if (kv.second.deleted) {
            s.set("deleted", true);
            s.set("deletedAt", kv.second.deleted_at);
        }
        if (kv.second.linked) s.set("linked", true);
        if (!kv.second.layout.empty()) s.set("layout", kv.second.layout);
        saves.push_back(s);
    }
    j.set("saves", saves);
    Json carts = Json::object();
    for (const auto& kv : m_cartridges) carts.set(kv.first, kv.second);
    j.set("cartridges", carts);
    Json locks = Json::object();
    for (const auto& kv : m_locks) {
        Json l = Json::object();
        l.set("instanceId", kv.second.instance_id);
        l.set("working", kv.second.working);
        if (kv.second.storing) l.set("storing", true);
        locks.set(kv.first, l);
    }
    j.set("locks", locks);
    std::string e;
    bool ok = m_write_metadata ? m_write_metadata(m_paths.library(), j.dump(), &e)
                               : platform::write_text_atomic(m_paths.library(), j.dump(), &e);
    if (!ok && e.empty()) e = "cannot write " + path_utf8(m_paths.library());
    if (!ok) PV_LOG("cannot write library.json: %s", e.c_str());
    if (err) *err = e;
    return ok;
}

} // namespace pv::app
