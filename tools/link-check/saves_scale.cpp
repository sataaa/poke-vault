// link-check saves-scale: what the save metadata costs as the saves grow.
//
//   link-check saves-scale --work DIR --save FILE [--sizes 10,100,1000]
//
// For each size, a library of that many made-up saves (each holding the bytes of --save, a Game
// Boy Advance game's 128 KiB of a fixed byte) is written under --work, then opened as the app
// opens it, rescanned unchanged, and one save is stored by a session. For each of these the
// table gives the save files read and their bytes, library.json's writes (count, bytes, the time
// spent writing it, and the time of the library calls, which hold its lock), and the save work of
// the frame that follows (the Pokédex's look at every save when the library changed, the Saves
// page's rows), then of the frame after it. Two ways of keeping what was read are measured: one
// cleared whenever the library changes, and the app's (app::SaveSummaries: a file read again only
// when it changed). Nothing is drawn and no game runs.
#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <sstream>
#include <stdexcept>

#include "app/Catalogue.hpp"
#include "app/RomScan.hpp"
#include "app/SaveLibrary.hpp"
#include "app/SaveSummaries.hpp"
#include "platform/Fs.hpp"

namespace {

using namespace pv;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

double ms_since(Clock::time_point a) { return std::chrono::duration<double, std::milli>(Clock::now() - a).count(); }

struct Writes {
    int count = 0;
    size_t bytes = 0;
    double ms = 0;
};

void measure(const fs::path& work, const std::vector<uint8_t>& gb_save, int size, bool app_cache) {
    std::string err;
    const std::vector<app::CatalogGame> games = app::parse_games_json(platform::read_text(platform::exe_dir() / "games.json"), &err);
    std::vector<app::InstalledGame> installed;
    std::vector<app::RomEntry> roms;
    std::vector<std::string> save_games, roster;
    for (const app::CatalogGame& g : games) {
        app::InstalledGame ig;
        ig.game = g;
        installed.push_back(ig);
        app::RomEntry e;
        e.path = g.id + ".rom";
        e.size = 1 << 20;
        e.mtime = "1";
        e.game_id = g.id;
        e.sha1 = "made-up";
        roms.push_back(e);
        roster.push_back(g.id);
        if (g.handheld() && app::format_for_game(g.id) != app::SaveFormat::Unknown && !app::has_own_save(g.id)) save_games.push_back(g.id);
    }
    if (save_games.empty()) throw std::runtime_error("no handheld game with a save in games.json");
    const fs::path root = work / (std::to_string(size) + (app_cache ? "-app" : "-cleared"));
    std::error_code ec;
    fs::remove_all(root, ec);
    const app::DataPaths paths{root};
    { // the made-up library (not measured): every cartridge's save, then loose saves up to the size
        app::SaveLibrary lib(paths);
        lib.load(&err);
        lib.set_installed(installed);
        int made = 0;
        for (const std::string& id : save_games) made += lib.cartridge_save(id).empty() ? 0 : 1;
        for (size_t k = 0; made < size; k++) {
            std::string id;
            if (lib.create_loose_save(save_games[k % save_games.size()], &id, &err) == app::SaveEdit::Ok) made++;
        }
        for (const std::string& id : save_games)
            for (const app::SaveRecord& r : lib.saves_for_game(id)) {
                const bool gba = app::is_gen3_format(app::format_for_game(id));
                const std::vector<uint8_t> bytes = gba ? std::vector<uint8_t>(131072, 0x11) : gb_save;
                platform::write_file_atomic(lib.canonical_path(r.id), bytes.data(), bytes.size());
            }
        lib.set_rom_scan("D:\\roms", roms);
    }
    Writes w;
    auto writer = [&w](const fs::path& f, const std::string& text, std::string* e) {
        const auto t = Clock::now();
        const bool ok = platform::write_text_atomic(f, text, e);
        w.count++, w.bytes += text.size(), w.ms += ms_since(t);
        return ok;
    };
    app::SaveLibrary lib(paths, writer);
    app::SaveSummaries cache;
    uint64_t cleared_at = ~0ull;
    std::map<std::string, app::SaveSummary> cleared;
    auto summary = [&](const std::string& id) -> app::SaveSummary {
        if (app_cache) return cache.save(lib, id);
        if (lib.revision() != cleared_at) cleared.clear(), cleared_at = lib.revision();
        auto it = cleared.find(id);
        if (it == cleared.end()) it = cleared.emplace(id, lib.summarize(id)).first;
        return it->second;
    };
    uint64_t dex_at = ~0ull;
    auto frame = [&]() {
        const auto t = Clock::now();
        if (lib.revision() != dex_at) { // the Pokédex: every save again when the library changed
            dex_at = lib.revision();
            for (const std::string& id : roster)
                for (const app::SaveRecord& r : lib.saves_for_game(id)) (void)summary(r.id);
        }
        int shown = 0; // the Saves page: six carts' rows, four saves of the open one
        for (const std::string& id : save_games)
            if (shown++ < 6) (void)summary(lib.cartridge_save(id));
        int n = 0;
        for (const app::SaveRecord& r : lib.saves_for_game(save_games[0]))
            if (n++ < 4) (void)summary(r.id);
        return ms_since(t);
    };
    auto row = [&](const char* what, const std::function<void()>& step) {
        const platform::ReadCount r0 = platform::read_count();
        const Writes w0 = w;
        const auto t = Clock::now();
        step();
        const double held = ms_since(t);
        const platform::ReadCount r1 = platform::read_count();
        const double f1 = frame(), f2 = frame();
        const platform::ReadCount r2 = platform::read_count();
        printf("%5d  %-8s %-17s library reads %4llu  page reads %5llu (%9llu bytes)  library.json %d writes, %7zu bytes, %6.1f ms writing, "
               "%7.1f ms in the calls  frame %8.2f ms, then %6.3f ms\n",
               size, app_cache ? "app" : "cleared", what, (unsigned long long)(r1.files - r0.files), (unsigned long long)(r2.files - r1.files),
               (unsigned long long)(r2.bytes - r1.bytes), w.count - w0.count, w.bytes - w0.bytes, w.ms - w0.ms, held, f1, f2);
        fflush(stdout);
    };
    // As the app starts: the library, its games twice (the shelf, then the ROMs folder's start), the scan.
    row("cold open", [&] {
        lib.load(&err);
        lib.set_installed(installed);
        lib.set_installed(installed);
        lib.set_rom_scan("D:\\roms", roms);
    });
    row("unchanged rescan", [&] { lib.set_rom_scan("D:\\roms", roms); }); // the same files: the games stay as they are
    // A session of the first game stores once.
    const std::string sid = lib.cartridge_save(save_games[0]);
    const fs::path working = paths.sessions() / "scale-1" / "save.sav";
    fs::create_directories(working.parent_path(), ec);
    lib.acquire(sid, "scale-1", working);
    lib.prepare_working_copy(sid, working, &err);
    std::vector<uint8_t> bytes = platform::read_bytes(working);
    if (!bytes.empty()) bytes[bytes.size() / 2] ^= 1;
    platform::write_file_atomic(working, bytes.data(), bytes.size());
    row("one changed save", [&] { lib.commit(sid, working, &err); });
    lib.release(sid);
    fs::remove_all(root, ec);
}

} // namespace

int saves_scale_main(int argc, char** argv) {
    fs::path work, save;
    std::vector<int> sizes = {10, 100, 1000};
    for (int i = 2; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        if (a == "--work") work = argv[i + 1];
        else if (a == "--save") save = argv[i + 1];
        else if (a == "--sizes") {
            sizes.clear();
            std::stringstream ss(argv[i + 1]);
            for (std::string n; std::getline(ss, n, ',');) sizes.push_back(atoi(n.c_str()));
        }
    }
    if (work.empty() || save.empty()) {
        fprintf(stderr, "usage: link-check saves-scale --work DIR --save FILE [--sizes 10,100,1000]\n");
        return 2;
    }
    bool read = false;
    const std::vector<uint8_t> gb_save = platform::read_bytes(save, &read);
    if (!read || gb_save.empty()) {
        fprintf(stderr, "FAIL saves-scale: cannot read %s\n", save.string().c_str());
        return 1;
    }
    try {
        for (int size : sizes)
            for (bool app_cache : {false, true}) measure(work, gb_save, size, app_cache);
    } catch (const std::exception& e) {
        fprintf(stderr, "FAIL saves-scale: %s\n", e.what());
        return 1;
    }
    puts("saves-scale done");
    return 0;
}
