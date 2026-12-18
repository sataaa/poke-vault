// Tests of the game runtime setup: the pins, SHA-256, and the install model with a fake
// server and a fake unpacker (every row of its edge cases), plus, on Windows, the real HTTP
// client against a server on 127.0.0.1 and the real unpacker. Included by test_main.cpp.
//
// Optional, with real files: host_tests ... <folder holding RetroArch.7z and RetroArch_cores.7z>
// <work folder> installs the pinned runtime from that folder into the work folder (no network).
// Optional, over the network: with PV_RUNTIME_DOWNLOAD_ROOT set to a folder, the real download
// from the pinned addresses into it, paused after 20 MB and resumed (about 430 MB).
#pragma once

#include "app/RuntimeInstall.hpp"
#include "app/RuntimePins.hpp"
#include "platform/Http.hpp"
#include "platform/Sha256.hpp"
#include "platform/Unpack.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#undef small // rpcndr.h
#undef near  // minwindef.h
#undef far
#pragma comment(lib, "ws2_32.lib")
#endif

static std::string runtime_archives_dir; // optional: real pinned archives
static std::string runtime_work_dir;     // optional: where the real install goes

using app::RuntimeError;
using app::RuntimeInstall;
using app::RuntimeState;

namespace rt {

// A fake archive: one line per file, "path\tcontent". Unpacking it writes those files.
std::string fake_archive(const std::vector<std::pair<std::string, std::string>>& files) {
    std::string s;
    for (const auto& [p, c] : files) s += p + "\t" + c + "\n";
    return s;
}

platform::UnpackOutcome fake_unpack(const fs::path& archive, const fs::path& dest, int strip, const std::vector<std::string>& members,
                                    const std::atomic<bool>&, const std::function<void()>& tick) {
    std::ifstream f(archive, std::ios::binary);
    std::string line;
    if (!f) return {false, false, "cannot open"};
    while (std::getline(f, line)) {
        const size_t tab = line.find('\t');
        if (tab == std::string::npos) return {false, false, "not an archive"};
        const std::string path = line.substr(0, tab);
        if (!members.empty() && std::find(members.begin(), members.end(), path) == members.end()) continue;
        std::string rel = path;
        for (int i = 0; i < strip; i++) rel = rel.substr(rel.find('/') + 1);
        write_file(dest / rel, line.substr(tab + 1));
        if (tick) tick();
    }
    return {true, false, ""};
}

struct Server {
    std::map<std::string, std::string> files; // url -> bytes
    bool ranges = true;
    platform::HttpResult fail = platform::HttpResult::Ok; // answer every request with this
    std::string fail_url;                                   // only this one ("" = all)
    uint64_t claim_total = 0;                               // answer with this size instead
    std::vector<std::pair<std::string, uint64_t>> requests; // url, offset
    std::function<void(uint64_t)> on_byte_count;            // after each piece, with the bytes sent
    size_t piece = 7;

    platform::HttpOutcome get(const std::string& url, uint64_t offset, const std::function<bool(const platform::HttpHead&)>& on_head,
                              const std::function<bool(const void*, size_t)>& on_data, const std::atomic<bool>& cancel) {
        requests.push_back({url, offset});
        if (fail != platform::HttpResult::Ok && (fail_url.empty() || fail_url == url)) return {fail, 404, "fake failure"};
        auto it = files.find(url);
        if (it == files.end()) return {platform::HttpResult::NotFound, 404, "HTTP 404"};
        const std::string& body = it->second;
        platform::HttpHead h;
        h.status = offset && ranges ? 206 : 200;
        h.offset = ranges ? offset : 0;
        h.total = claim_total ? claim_total : body.size();
        if (!on_head(h)) return {platform::HttpResult::Stopped, h.status, "stopped"};
        uint64_t sent = 0;
        for (size_t at = (size_t)h.offset; at < body.size(); at += piece) {
            if (cancel) return {platform::HttpResult::Cancelled, h.status, "cancelled"};
            const size_t n = std::min(piece, body.size() - at);
            if (!on_data(body.data() + at, n)) return {platform::HttpResult::Stopped, h.status, "stopped"};
            sent += n;
            if (on_byte_count) on_byte_count(sent);
        }
        return {platform::HttpResult::Ok, h.status, ""};
    }
};

std::string sha(const std::string& s) { return platform::sha256_hex(s.data(), s.size()); }

struct Fixture {
    std::string ra, cores;   // archive bytes
    app::RuntimePins pins;
    Server server;
    uint64_t free_bytes = 10ull << 30;
    fs::path root;
    app::RuntimePaths paths;

    explicit Fixture(const char* name, int set_version = 1, const std::string& exe = "EXE-1") {
        root = fresh_dir(name);
        paths = app::RuntimePaths(root / "retroarch");
        ra = fake_archive({{"RA/retroarch.exe", exe}, {"RA/lib.dll", "LIB"}, {"RA/assets/menu.png", "PNG"}, {"RA/shaders/x.slang", "SL"}});
        cores = fake_archive({{"RA/cores/gambatte_libretro.dll", "GAMBATTE"}, {"RA/cores/mupen64plus_next_libretro.dll", "MUPEN"},
                              {"RA/cores/other_libretro.dll", "OTHER"}});
        const std::string json = std::string("{\"setVersion\":") + std::to_string(set_version) +
                                 ",\"name\":\"RetroArch 9.9\",\"version\":\"9.9\",\"executable\":\"retroarch.exe\","
                                 "\"cores\":{\"gambatte\":\"cores/gambatte_libretro.dll\"},\"archives\":["
                                 "{\"name\":\"RetroArch.7z\",\"url\":\"https://example.test/RetroArch.7z\",\"size\":" +
                                 std::to_string(ra.size()) + ",\"sha256\":\"" + sha(ra) +
                                 "\",\"root\":\"RA\",\"unpack\":\"all\",\"unpackedSize\":20,\"unpackedFiles\":4,\"files\":{"
                                 "\"retroarch.exe\":\"" + sha(exe) + "\",\"lib.dll\":\"" + sha("LIB") + "\"}},"
                                 "{\"name\":\"RetroArch_cores.7z\",\"url\":\"https://example.test/RetroArch_cores.7z\",\"size\":" +
                                 std::to_string(cores.size()) + ",\"sha256\":\"" + sha(cores) +
                                 "\",\"root\":\"RA\",\"unpack\":\"listed\",\"unpackedSize\":13,\"files\":{"
                                 "\"cores/gambatte_libretro.dll\":\"" + sha("GAMBATTE") + "\",\"cores/mupen64plus_next_libretro.dll\":\"" +
                                 sha("MUPEN") + "\"}}],\"credits\":[]}";
        std::string err;
        CHECK(app::parse_runtime_pins(json, &pins, &err));
        if (!err.empty()) printf("  pins: %s\n", err.c_str());
        server.files["https://example.test/RetroArch.7z"] = ra;
        server.files["https://example.test/RetroArch_cores.7z"] = cores;
    }

    std::unique_ptr<RuntimeInstall> make() {
        RuntimeInstall::Hooks h;
        h.fetch = [this](const std::string& url, uint64_t offset, const std::function<bool(const platform::HttpHead&)>& on_head,
                         const std::function<bool(const void*, size_t)>& on_data,
                         const std::atomic<bool>& cancel) { return server.get(url, offset, on_head, on_data, cancel); };
        h.unpack = fake_unpack;
        h.free_space = [this](const fs::path&) { return free_bytes; };
        auto r = std::make_unique<RuntimeInstall>(pins, paths, h);
        r->probe();
        return r;
    }

    std::string installed(const std::string& rel) const { return platform::read_text(paths.install / rel); }
    bool nothing_installed() const { return !fs::exists(paths.install) && !fs::exists(paths.staging()); }
};

} // namespace rt

static void test_sha256() {
    CHECK(rt::sha("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(rt::sha("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(rt::sha("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    platform::Sha256 h;
    const std::string a(1000, 'a');
    for (int i = 0; i < 1000; i++) h.update(a.data(), a.size()); // a million 'a', in pieces
    CHECK(h.finish_hex() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    const fs::path f = fresh_dir("sha") / "f.bin";
    write_file(f, "abc");
    CHECK(platform::sha256_file(f) == rt::sha("abc"));
    CHECK(platform::sha256_file(fresh_dir("sha") / "missing").empty());
}

static void test_runtime_pins() {
    // The pins the app ships with.
    const fs::path shipped = fs::path(games_json_path).parent_path() / "runtime.json";
    app::RuntimePins p;
    std::string err;
    CHECK(app::parse_runtime_pins(platform::read_text(shipped), &p, &err));
    if (!err.empty()) printf("  %s\n", err.c_str());
    CHECK(p.set_version >= 1);
    CHECK(p.executable == "retroarch.exe");
    CHECK(p.archives.size() == 3);
    CHECK(p.archive_of("retroarch.exe") != nullptr);
    CHECK(p.archive_of("cores/gambatte_libretro.dll") != nullptr);
    CHECK(p.archive_of("cores/mupen64plus_next_libretro.dll") != nullptr);
    CHECK(p.archive_of("cores/mgba_libretro.dll") != nullptr);
    CHECK(p.archive_of("cores/gpsp_libretro.dll") != nullptr);
    CHECK(p.archive_of("cores/pokemini_libretro.dll") != nullptr);
    CHECK(p.archive_of("cores/melondsds_libretro.dll") != nullptr);
    CHECK(p.cores.size() == 6);
    // The Game Boy Advance core came with set 2, its link core (gpSP) with set 3, Dolphin with 4, the
    // Pokémon mini's core (PokeMini, from the same pinned cores archive) with 5, the Nintendo DS's
    // (melonDS DS, the same archive) with 6.
    CHECK(p.set_version >= 6);
    for (const auto& a : p.archives)
        CHECK(a.url.rfind("https://buildbot.libretro.com/stable/", 0) == 0 || a.url.rfind("https://dl.dolphin-emu.org/releases/", 0) == 0);
    CHECK(p.download_size() > 400ull << 20 && p.download_size() < 500ull << 20);
    CHECK(p.credits.size() == 8);
    // Dolphin, in its own folder of the install; never its updater as a program we run.
    CHECK(p.dolphin.present() && p.dolphin.version == "2609b");
    CHECK(p.dolphin.executable == "dolphin/Dolphin.exe" && p.dolphin.tool == "dolphin/DolphinTool.exe");
    CHECK(p.dolphin.folder() == "dolphin");
    const app::PinnedArchive* dol = p.archive_of(p.dolphin.executable);
    CHECK(dol && dol->dest == "dolphin" && dol->root == "Dolphin-x64" && dol->unpack_all);
    if (dol) {
        CHECK(dol->sha256 == "926eb7594d885b4fba8fd9807058d90618efab4b3d75d1ef297022ba14925133");
        CHECK(dol->member("dolphin/Dolphin.exe") == "Dolphin-x64/Dolphin.exe");
        CHECK(dol->member("dolphin/QtPlugins/platforms/qwindows.dll") == "Dolphin-x64/QtPlugins/platforms/qwindows.dll");
        CHECK(dol->inner("dolphin/Dolphin.exe") == "Dolphin.exe");
    }
    CHECK(p.archive_of("dolphin/Dolphin.exe") && p.archive_of("dolphin/DolphinTool.exe"));
    CHECK(app::vc_runtime_files().size() == 6);
    // Odd files are refused.
    rt::Fixture fx("pins");
    auto refused = [&](const std::string& from, const std::string& to) {
        std::string text = platform::read_text(shipped);
        const size_t at = text.find(from);
        CHECK(at != std::string::npos);
        text.replace(at, from.size(), to);
        app::RuntimePins q;
        std::string e;
        return !app::parse_runtime_pins(text, &q, &e) && !e.empty();
    };
    CHECK(refused("https://buildbot.libretro.com/stable/1.22.2/windows/x86_64/RetroArch.7z", "http://buildbot.libretro.com/RetroArch.7z"));
    CHECK(refused("\"retroarch.exe\": \"81c11b6f", "\"../retroarch.exe\": \"81c11b6f"));
    CHECK(refused("81c11b6f24932bf7918f05eee8928035bff3887335fd2a081507c75e9d94d06a", "81C11B6F"));
    CHECK(refused("\"setVersion\": 6", "\"setVersion\": 0"));
    CHECK(refused("\"dolphin/DolphinTool.exe\": \"", "\"DolphinTool.exe\": \"")); // outside its folder
    CHECK(refused("\"tool\": \"dolphin/DolphinTool.exe\"", "\"tool\": \"dolphin/Missing.exe\""));
    CHECK(refused("\"size\": 202509078", "\"size\": -5"));
    CHECK(app::is_safe_relative_path("cores/a.dll"));
    CHECK(!app::is_safe_relative_path("cores/../../a.dll"));
    CHECK(!app::is_safe_relative_path("C:/a.dll"));
    CHECK(!app::is_safe_relative_path("/a.dll"));
    CHECK(!app::is_safe_relative_path("a\\b.dll"));
}

static void test_runtime_happy_path() {
    rt::Fixture fx("rt-happy");
    auto r = fx.make();
    CHECK(r->status().state == RuntimeState::Missing);
    CHECK(!r->ready());
    CHECK(fx.server.requests.empty()); // nothing before Download
    r->download();
    r->wait_idle();
    const auto s = r->status();
    CHECK(s.state == RuntimeState::Ready);
    CHECK(r->ready());
    CHECK(s.installed_set == 1 && s.installed_name == "RetroArch 9.9");
    CHECK(fx.installed("retroarch.exe") == "EXE-1");
    CHECK(fx.installed("assets/menu.png") == "PNG");
    CHECK(fx.installed("cores/gambatte_libretro.dll") == "GAMBATTE");
    CHECK(fx.installed("cores/mupen64plus_next_libretro.dll") == "MUPEN");
    CHECK(!fs::exists(fx.paths.install / "cores/other_libretro.dll")); // not pinned: not unpacked
    CHECK(fs::exists(fx.paths.marker()));
    CHECK(!fs::exists(fx.paths.downloads()));
    CHECK(!fs::exists(fx.paths.staging()));
    CHECK(!fs::exists(fx.paths.work)); // nothing is left beside the install
    CHECK(fx.server.requests.size() == 2);
    for (const auto& q : fx.server.requests) CHECK(q.second == 0);
    // Already installed: a new start finds it and fetches nothing.
    fx.server.requests.clear();
    auto again = fx.make();
    CHECK(again->status().state == RuntimeState::Ready);
    again->check_files();
    again->wait_idle();
    CHECK(again->status().state == RuntimeState::Ready);
    CHECK(fx.server.requests.empty());
}

static void test_runtime_tampered() {
    rt::Fixture fx("rt-tampered");
    std::string bad = fx.cores;
    bad[3] ^= 1; // same size, other bytes
    fx.server.files["https://example.test/RetroArch_cores.7z"] = bad;
    auto r = fx.make();
    r->download();
    r->wait_idle();
    const auto s = r->status();
    CHECK(s.state == RuntimeState::Failed);
    CHECK(s.error == RuntimeError::Mismatch);
    CHECK(s.part == "RetroArch_cores.7z");
    CHECK(!s.details.empty());
    CHECK(fx.nothing_installed());
    CHECK(!fs::exists(fx.paths.downloads() / "RetroArch_cores.7z"));
    CHECK(!fs::exists(fx.paths.downloads() / "RetroArch_cores.7z.part")); // the partial is deleted
    CHECK(!r->ready());
    // A program inside an archive that matches its own pin, but not the program's.
    rt::Fixture fy("rt-tampered-inner");
    fy.ra = rt::fake_archive({{"RA/retroarch.exe", "EVIL!"}, {"RA/lib.dll", "LIB"}, {"RA/assets/menu.png", "PNG"}});
    fy.server.files["https://example.test/RetroArch.7z"] = fy.ra;
    for (auto& a : fy.pins.archives)
        if (a.name == "RetroArch.7z") a.size = fy.ra.size(), a.sha256 = rt::sha(fy.ra);
    auto q = fy.make();
    q->download();
    q->wait_idle();
    CHECK(q->status().error == RuntimeError::Mismatch);
    CHECK(q->status().part == "RetroArch.7z");
    CHECK(fy.nothing_installed());
}

static void test_runtime_file_gone_and_offline() {
    {
        rt::Fixture fx("rt-gone");
        fx.server.files.erase("https://example.test/RetroArch_cores.7z"); // 404
        auto r = fx.make();
        r->download();
        r->wait_idle();
        CHECK(r->status().state == RuntimeState::Failed);
        CHECK(r->status().error == RuntimeError::FileGone);
        CHECK(r->status().part == "RetroArch_cores.7z");
        CHECK(fx.nothing_installed());
    }
    {
        rt::Fixture fx("rt-moved"); // the server has another build of that name now
        fx.server.claim_total = 12345;
        auto r = fx.make();
        r->download();
        r->wait_idle();
        CHECK(r->status().error == RuntimeError::FileGone); // not a hash error
        CHECK(fx.nothing_installed());
    }
    {
        rt::Fixture fx("rt-offline");
        fx.server.fail = platform::HttpResult::Offline;
        auto r = fx.make();
        r->download();
        r->wait_idle();
        CHECK(r->status().state == RuntimeState::Failed);
        CHECK(r->status().error == RuntimeError::Offline);
        CHECK(fx.nothing_installed());
        // Try again once the network is back.
        fx.server.fail = platform::HttpResult::Ok;
        r->retry();
        r->wait_idle();
        CHECK(r->status().state == RuntimeState::Ready);
    }
}

static void test_runtime_resume() {
    rt::Fixture fx("rt-resume");
    fx.server.piece = 5;
    uint64_t paused_at = 0;
    {
        auto r = fx.make();
        RuntimeInstall* raw = r.get();
        fx.server.on_byte_count = [&](uint64_t sent) {
            if (sent >= 20 && paused_at == 0) {
                paused_at = sent;
                raw->pause();
            }
        };
        r->download();
        r->wait_idle();
        CHECK(r->status().state == RuntimeState::Paused);
        CHECK(fs::file_size(fx.paths.downloads() / "RetroArch.7z.part") == paused_at);
        fx.server.on_byte_count = nullptr;
        // The app closes here.
    }
    fx.server.requests.clear();
    auto r = fx.make(); // and opens again
    CHECK(r->status().state == RuntimeState::Missing);
    CHECK(r->status().resumable);
    r->download();
    r->wait_idle();
    CHECK(r->status().state == RuntimeState::Ready);
    CHECK(!fx.server.requests.empty() && fx.server.requests[0].second == paused_at); // the same byte
    CHECK(fx.installed("retroarch.exe") == "EXE-1");

    // Pause, then Resume in the same run; Cancel keeps the partial too.
    rt::Fixture fy("rt-resume-2");
    fy.server.piece = 4;
    auto q = fy.make();
    RuntimeInstall* raw = q.get();
    int step = 0;
    fy.server.on_byte_count = [&](uint64_t sent) {
        if (sent >= 8 && step == 0) step = 1, raw->pause();
    };
    q->download();
    q->wait_idle();
    CHECK(q->status().state == RuntimeState::Paused);
    CHECK(q->status().done == 8);
    fy.server.on_byte_count = [&](uint64_t sent) {
        if (sent >= 8 && step == 1) step = 2, raw->cancel();
    };
    q->resume();
    q->wait_idle();
    CHECK(q->status().state == RuntimeState::Missing);
    CHECK(q->status().resumable);
    CHECK(fs::file_size(fy.paths.downloads() / "RetroArch.7z.part") == 16);
    fy.server.on_byte_count = nullptr;
    fy.server.requests.clear();
    q->download();
    q->wait_idle();
    CHECK(q->status().state == RuntimeState::Ready);
    CHECK(fy.server.requests[0].second == 16);
}

static void test_runtime_no_range() {
    rt::Fixture fx("rt-norange");
    fs::create_directories(fx.paths.downloads());
    write_file(fx.paths.downloads() / "RetroArch.7z.part", fx.ra.substr(0, 10));
    fx.server.ranges = false; // answers 200 with the whole file
    auto r = fx.make();
    CHECK(r->status().resumable);
    r->download();
    r->wait_idle();
    CHECK(r->status().state == RuntimeState::Ready);
    CHECK(fx.server.requests[0].second == 10);
    CHECK(fx.installed("retroarch.exe") == "EXE-1");
    // A partial that is longer than the file is thrown away.
    rt::Fixture fy("rt-toolong");
    fs::create_directories(fy.paths.downloads());
    write_file(fy.paths.downloads() / "RetroArch.7z.part", fy.ra + "garbage");
    auto q = fy.make();
    q->download();
    q->wait_idle();
    CHECK(q->status().state == RuntimeState::Ready);
    CHECK(fy.server.requests[0].second == 0);
}

static void test_runtime_damaged_repair() {
    rt::Fixture fx("rt-repair");
    auto r = fx.make();
    r->download();
    r->wait_idle();
    CHECK(r->ready());
    write_file(fx.paths.install / "cores/gambatte_libretro.dll", "GAMBATTX"); // altered
    write_file(fx.paths.install / "saves-left-alone.txt", "MINE");            // the swap would lose this
    r->check_files();
    r->wait_idle();
    auto s = r->status();
    CHECK(s.state == RuntimeState::Damaged);
    CHECK(s.bad_files == std::vector<std::string>{"cores/gambatte_libretro.dll"});
    CHECK(!r->ready());
    fx.server.requests.clear();
    r->repair();
    r->wait_idle();
    s = r->status();
    CHECK(s.state == RuntimeState::Ready);
    CHECK(s.bad_files.empty());
    CHECK(fx.installed("cores/gambatte_libretro.dll") == "GAMBATTE");
    CHECK(fx.installed("saves-left-alone.txt") == "MINE"); // only the bad file was replaced
    CHECK(fx.server.requests.size() == 1 && fx.server.requests[0].first == "https://example.test/RetroArch_cores.7z");
    // A deleted program is found at start, without hashing.
    fs::remove(fx.paths.install / "lib.dll");
    auto again = fx.make();
    CHECK(again->status().state == RuntimeState::Damaged);
    CHECK(again->status().bad_files == std::vector<std::string>{"lib.dll"});
    again->repair();
    again->wait_idle();
    CHECK(again->status().state == RuntimeState::Ready);
    CHECK(fx.installed("lib.dll") == "LIB");
}

// Dolphin unpacks into its own folder of the install, and the app's copy of the Visual C++
// runtime goes beside it: pinned in the marker, checked by Check files and put back by Repair.
static void test_runtime_dolphin_folder() {
    const fs::path root = fresh_dir("rt-dolphin");
    const app::RuntimePaths paths(root / "retroarch");
    const std::string ra = rt::fake_archive({{"RA/retroarch.exe", "EXE"}, {"RA/cores/gambatte_libretro.dll", "GAMBATTE"}});
    const std::string dol = rt::fake_archive({{"Dolphin-x64/Dolphin.exe", "DOLPHIN"}, {"Dolphin-x64/DolphinTool.exe", "TOOL"},
                                              {"Dolphin-x64/Sys/GC/font_western.bin", "FONT"}, {"Dolphin-x64/Updater.exe", "UPD"}});
    const std::string json = "{\"setVersion\":4,\"name\":\"R\",\"version\":\"1\",\"executable\":\"retroarch.exe\","
                             "\"cores\":{\"gambatte\":\"cores/gambatte_libretro.dll\"},"
                             "\"dolphin\":{\"version\":\"9z\",\"executable\":\"dolphin/Dolphin.exe\",\"tool\":\"dolphin/DolphinTool.exe\"},"
                             "\"archives\":[{\"name\":\"RetroArch.7z\",\"url\":\"https://example.test/RetroArch.7z\",\"size\":" +
                             std::to_string(ra.size()) + ",\"sha256\":\"" + rt::sha(ra) +
                             "\",\"root\":\"RA\",\"unpack\":\"all\",\"unpackedFiles\":2,\"files\":{\"retroarch.exe\":\"" + rt::sha("EXE") +
                             "\",\"cores/gambatte_libretro.dll\":\"" + rt::sha("GAMBATTE") + "\"}},"
                             "{\"name\":\"dolphin.7z\",\"url\":\"https://example.test/dolphin.7z\",\"size\":" + std::to_string(dol.size()) +
                             ",\"sha256\":\"" + rt::sha(dol) +
                             "\",\"root\":\"Dolphin-x64\",\"dest\":\"dolphin\",\"unpack\":\"all\",\"unpackedFiles\":4,\"files\":{"
                             "\"dolphin/Dolphin.exe\":\"" + rt::sha("DOLPHIN") + "\",\"dolphin/DolphinTool.exe\":\"" + rt::sha("TOOL") +
                             "\",\"dolphin/Updater.exe\":\"" + rt::sha("UPD") + "\"}}],\"credits\":[]}";
    app::RuntimePins pins;
    std::string err;
    CHECK(app::parse_runtime_pins(json, &pins, &err));
    if (!err.empty()) printf("  pins: %s\n", err.c_str());
    const fs::path vc = root / "app" / "vc-runtime";
    // The app's copy, with the manifest the build writes.
    auto ship_vc = [&](const std::string& prefix) {
        std::string manifest;
        for (const std::string& f : app::vc_runtime_files()) {
            write_file(vc / f, prefix + f);
            manifest += rt::sha(prefix + f) + " *" + f + "\n";
        }
        write_file(vc / app::kVcManifest, manifest);
    };
    ship_vc("VC-");
    rt::Server server;
    server.files["https://example.test/RetroArch.7z"] = ra;
    server.files["https://example.test/dolphin.7z"] = dol;
    auto make = [&](const fs::path& vc_dir) {
        RuntimeInstall::Hooks h;
        h.fetch = [&](const std::string& url, uint64_t offset, const std::function<bool(const platform::HttpHead&)>& on_head,
                      const std::function<bool(const void*, size_t)>& on_data,
                      const std::atomic<bool>& cancel) { return server.get(url, offset, on_head, on_data, cancel); };
        h.unpack = rt::fake_unpack;
        h.free_space = [](const fs::path&) { return 10ull << 30; };
        h.vc_runtime = vc_dir;
        auto r = std::make_unique<RuntimeInstall>(pins, paths, h);
        r->probe();
        return r;
    };
    auto r = make(vc);
    r->download();
    r->wait_idle();
    CHECK(r->status().state == RuntimeState::Ready);
    CHECK(platform::read_text(paths.install / "retroarch.exe") == "EXE");
    CHECK(platform::read_text(paths.install / "dolphin/Dolphin.exe") == "DOLPHIN");
    CHECK(platform::read_text(paths.install / "dolphin/Sys/GC/font_western.bin") == "FONT");
    CHECK(!fs::exists(paths.install / "Dolphin.exe"));
    for (const std::string& f : app::vc_runtime_files()) CHECK(platform::read_text(paths.install / "dolphin" / f) == "VC-" + f);
    const std::string marker = platform::read_text(paths.marker());
    CHECK(marker.find("dolphin/vcruntime140.dll") != std::string::npos);
    CHECK(marker.find(rt::sha("VC-vcruntime140.dll")) != std::string::npos);
    // A changed runtime file is found and put back from the app's copy, without a download.
    write_file(paths.install / "dolphin/msvcp140.dll", "BROKEN");
    r->check_files();
    r->wait_idle();
    CHECK(r->status().state == RuntimeState::Damaged);
    CHECK(r->status().bad_files == std::vector<std::string>{"dolphin/msvcp140.dll"});
    server.requests.clear();
    r->repair();
    r->wait_idle();
    CHECK(r->status().state == RuntimeState::Ready);
    CHECK(platform::read_text(paths.install / "dolphin/msvcp140.dll") == "VC-msvcp140.dll");
    CHECK(server.requests.empty());
    // A Dolphin program goes back from its archive, into Dolphin's folder.
    write_file(paths.install / "dolphin/DolphinTool.exe", "BAD");
    r->check_files();
    r->wait_idle();
    r->repair();
    r->wait_idle();
    CHECK(r->status().state == RuntimeState::Ready);
    CHECK(platform::read_text(paths.install / "dolphin/DolphinTool.exe") == "TOOL");
    // An app that ships a newer runtime: at its start the newer files replace the older ones beside
    // Dolphin and the marker records them; Check files then finds nothing wrong.
    r.reset();
    ship_vc("VC2-");
    r = make(vc);
    CHECK(r->status().state == RuntimeState::Ready);
    for (const std::string& f : app::vc_runtime_files()) CHECK(platform::read_text(paths.install / "dolphin" / f) == "VC2-" + f);
    CHECK(platform::read_text(paths.marker()).find(rt::sha("VC2-vcruntime140.dll")) != std::string::npos);
    CHECK(!fs::exists(paths.install / "dolphin/vcruntime140.dll.new"));
    r->check_files();
    r->wait_idle();
    CHECK(r->status().state == RuntimeState::Ready && r->status().bad_files.empty());
    // A Repair copies the app's (newer) copy too, and records it.
    write_file(paths.install / "dolphin/msvcp140.dll", "BROKEN");
    r->check_files();
    r->wait_idle();
    r->repair();
    r->wait_idle();
    CHECK(r->status().state == RuntimeState::Ready);
    CHECK(platform::read_text(paths.install / "dolphin/msvcp140.dll") == "VC2-msvcp140.dll");
    // A copy that does not match the manifest never takes the place of the file beside Dolphin.
    {
        std::string err;
        write_file(root / "vc-bad" / "x.dll", "OTHER");
        write_file(root / "vc-bad" / "target.dll", "KEEP");
        CHECK(!app::copy_vc_file(root / "vc-bad" / "x.dll", root / "vc-bad" / "target.dll", rt::sha("EXPECTED"), &err));
        CHECK(platform::read_text(root / "vc-bad" / "target.dll") == "KEEP" && !fs::exists(root / "vc-bad" / "target.dll.new"));
        CHECK(app::copy_vc_file(root / "vc-bad" / "x.dll", root / "vc-bad" / "target.dll", rt::sha("OTHER"), &err));
        CHECK(platform::read_text(root / "vc-bad" / "target.dll") == "OTHER");
    }
    // The manifest names exactly the six files.
    {
        std::vector<std::pair<std::string, std::string>> m;
        std::string text;
        for (const std::string& f : app::vc_runtime_files()) text += rt::sha(f) + " *" + f + "\r\n";
        CHECK(app::parse_vc_manifest(text, &m) && m.size() == 6);
        CHECK(!app::parse_vc_manifest(text + rt::sha("x") + " *other.dll\n", &m));
        CHECK(!app::parse_vc_manifest(text.substr(0, text.find('\n') + 1), &m));
        CHECK(!app::parse_vc_manifest(text + text.substr(0, text.find('\n') + 1), &m));
    }
    // Without the app's copy: Dolphin alone (it uses the PC's runtime).
    std::error_code ec;
    fs::remove_all(paths.install, ec);
    auto bare = make(root / "no-such-folder");
    bare->download();
    bare->wait_idle();
    CHECK(bare->status().state == RuntimeState::Ready);
    CHECK(fs::exists(paths.install / "dolphin/Dolphin.exe"));
    CHECK(!fs::exists(paths.install / "dolphin/vcruntime140.dll"));
}

static void test_runtime_disk_full() {
    rt::Fixture fx("rt-full");
    fx.free_bytes = 1000;
    auto r = fx.make();
    r->download();
    r->wait_idle();
    CHECK(r->status().state == RuntimeState::Failed);
    CHECK(r->status().error == RuntimeError::DiskFull);
    CHECK(r->status().need_mb > 0);
    CHECK(fx.server.requests.empty());
    CHECK(fx.nothing_installed());
}

static void test_runtime_update() {
    rt::Fixture old_set("rt-update", 1, "EXE-1");
    {
        auto r = old_set.make();
        r->download();
        r->wait_idle();
        CHECK(r->status().state == RuntimeState::Ready);
    }
    // The app now ships set 2, in the same folders.
    rt::Fixture fx("rt-update-2", 2, "EXE-2");
    fx.paths = old_set.paths;
    auto r = fx.make();
    CHECK(r->status().state == RuntimeState::UpdateAvailable);
    CHECK(r->ready()); // the old set still plays
    r->update();
    r->wait_idle();
    CHECK(r->status().state == RuntimeState::Ready);
    CHECK(r->status().installed_set == 2);
    CHECK(fx.installed("retroarch.exe") == "EXE-2");
    // Without a newer set there is nothing to update.
    auto same = fx.make();
    CHECK(same->status().state == RuntimeState::Ready);
}

static void test_runtime_folder() {
    {
        rt::Fixture fx("rt-folder");
        const fs::path dir = fx.root / "offline";
        write_file(dir / "RetroArch.7z", fx.ra);
        write_file(dir / "RetroArch_cores.7z", fx.cores);
        fx.server.fail = platform::HttpResult::Offline; // no network at all
        auto r = fx.make();
        r->use_folder(dir);
        r->wait_idle();
        CHECK(r->status().state == RuntimeState::Ready);
        CHECK(fx.server.requests.empty());
        CHECK(fx.installed("cores/mupen64plus_next_libretro.dll") == "MUPEN");
        CHECK(fs::exists(dir / "RetroArch.7z")); // the player's files stay
    }
    {
        rt::Fixture fx("rt-folder-tree"); // an unpacked RetroArch with its cores
        const fs::path dir = fx.root / "RetroArch-Win64";
        write_file(dir / "retroarch.exe", "EXE-1");
        write_file(dir / "lib.dll", "LIB");
        write_file(dir / "unknown.dll", "??");
        write_file(dir / "assets/menu.png", "PNG");
        write_file(dir / "cores/gambatte_libretro.dll", "GAMBATTE");
        write_file(dir / "cores/mupen64plus_next_libretro.dll", "MUPEN");
        auto r = fx.make();
        r->use_folder(dir);
        r->wait_idle();
        CHECK(r->status().state == RuntimeState::Ready);
        CHECK(fx.installed("assets/menu.png") == "PNG");
        CHECK(!fs::exists(fx.paths.install / "unknown.dll")); // programs only when pinned
        CHECK(fx.server.requests.empty());
    }
    {
        rt::Fixture fx("rt-folder-short");
        const fs::path dir = fx.root / "offline";
        write_file(dir / "RetroArch.7z", fx.ra);
        auto r = fx.make();
        r->use_folder(dir);
        r->wait_idle();
        CHECK(r->status().error == RuntimeError::FolderIncomplete);
        CHECK(r->status().part == "RetroArch_cores.7z");
        CHECK(fx.nothing_installed());
    }
    {
        rt::Fixture fx("rt-folder-tampered");
        const fs::path dir = fx.root / "offline";
        std::string bad = fx.ra;
        bad[0] ^= 1;
        write_file(dir / "RetroArch.7z", bad);
        write_file(dir / "RetroArch_cores.7z", fx.cores);
        auto r = fx.make();
        r->use_folder(dir);
        r->wait_idle();
        CHECK(r->status().error == RuntimeError::Mismatch);
        CHECK(fx.nothing_installed());
        CHECK(fs::exists(dir / "RetroArch.7z")); // not ours to delete
    }
}

static void test_runtime_unpack_failure_and_swap() {
    rt::Fixture fx("rt-unpack");
    auto r = fx.make();
    r->download();
    r->wait_idle();
    CHECK(r->ready());
    // A swap that stopped half way (install moved aside, new one not in place) is undone at start.
    fs::create_directories(fx.paths.work);
    fs::rename(fx.paths.install, fx.paths.old());
    auto again = fx.make();
    CHECK(again->status().state == RuntimeState::Ready);
    CHECK(fx.installed("retroarch.exe") == "EXE-1");
    // Windows cannot unpack (Windows 10's tar has no 7z): a clear error, the old install untouched.
    rt::Fixture fy("rt-unpack-2");
    auto q = std::make_unique<RuntimeInstall>(fy.pins, fy.paths, [&] {
        RuntimeInstall::Hooks h;
        h.fetch = [&](const std::string& url, uint64_t offset, const std::function<bool(const platform::HttpHead&)>& on_head,
                      const std::function<bool(const void*, size_t)>& on_data,
                      const std::atomic<bool>& cancel) { return fy.server.get(url, offset, on_head, on_data, cancel); };
        h.unpack = [](const fs::path&, const fs::path&, int, const std::vector<std::string>&, const std::atomic<bool>&,
                      const std::function<void()>&) { return platform::UnpackOutcome{false, false, "Unrecognized archive format"}; };
        h.free_space = [](const fs::path&) { return 10ull << 30; };
        return h;
    }());
    q->probe();
    q->download();
    q->wait_idle();
    CHECK(q->status().error == RuntimeError::Unpack);
    CHECK(fy.nothing_installed());
}

#ifdef _WIN32
// A tiny HTTP server on 127.0.0.1 for the real client: one file, with or without ranges.
struct LoopbackServer {
    SOCKET listener = INVALID_SOCKET;
    int port = 0;
    std::string body;
    bool ranges = true;
    int status_override = 0;
    std::thread thread;
    std::atomic<bool> stop{false};
    std::vector<std::string> seen; // request heads

    bool start() {
        WSADATA w;
        WSAStartup(MAKEWORD(2, 2), &w);
        listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in a = {};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = 0;
        if (bind(listener, (sockaddr*)&a, sizeof a) != 0 || listen(listener, 4) != 0) return false;
        int len = sizeof a;
        getsockname(listener, (sockaddr*)&a, &len);
        port = ntohs(a.sin_port);
        thread = std::thread([this] { serve(); });
        return true;
    }
    void serve() {
        while (!stop) {
            SOCKET c = accept(listener, NULL, NULL);
            if (c == INVALID_SOCKET) return;
            std::string head;
            char buf[1024];
            while (head.find("\r\n\r\n") == std::string::npos) {
                const int n = recv(c, buf, sizeof buf, 0);
                if (n <= 0) break;
                head.append(buf, n);
            }
            seen.push_back(head);
            uint64_t from = 0;
            const size_t r = head.find("Range: bytes=");
            if (ranges && r != std::string::npos) from = std::stoull(head.substr(r + 13));
            std::string reply;
            if (status_override) {
                reply = "HTTP/1.1 " + std::to_string(status_override) + " X\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            } else if (from > 0) {
                reply = "HTTP/1.1 206 Partial Content\r\nContent-Length: " + std::to_string(body.size() - from) + "\r\nContent-Range: bytes " +
                        std::to_string(from) + "-" + std::to_string(body.size() - 1) + "/" + std::to_string(body.size()) +
                        "\r\nConnection: close\r\n\r\n" + body.substr((size_t)from);
            } else {
                reply = "HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
            }
            send(c, reply.data(), (int)reply.size(), 0);
            shutdown(c, SD_SEND);
            closesocket(c);
        }
    }
    ~LoopbackServer() {
        stop = true;
        if (listener != INVALID_SOCKET) closesocket(listener);
        if (thread.joinable()) thread.join();
    }
};

static void test_runtime_http_loopback() {
    LoopbackServer srv;
    srv.body = std::string(300000, 'x') + "end";
    CHECK(srv.start());
    const std::string url = "http://127.0.0.1:" + std::to_string(srv.port) + "/RetroArch.7z";
    std::atomic<bool> cancel{false};
    std::string got;
    platform::HttpHead head;
    auto get = [&](uint64_t offset) {
        got.clear();
        return platform::http_get(
            url, offset, [&](const platform::HttpHead& h) { head = h; return true; },
            [&](const void* d, size_t n) { got.append((const char*)d, n); return true; }, cancel);
    };
    auto r = get(0);
    CHECK(r.result == platform::HttpResult::Ok);
    CHECK(got == srv.body);
    CHECK(head.total == srv.body.size() && head.offset == 0);
    r = get(299990);
    CHECK(r.result == platform::HttpResult::Ok && r.status == 206);
    CHECK(head.offset == 299990 && head.total == srv.body.size());
    CHECK(got == srv.body.substr(299990));
    CHECK(srv.seen.back().find("Range: bytes=299990-") != std::string::npos);
    srv.ranges = false;
    r = get(299990);
    CHECK(r.result == platform::HttpResult::Ok && r.status == 200 && head.offset == 0 && got == srv.body);
    srv.status_override = 404;
    CHECK(get(0).result == platform::HttpResult::NotFound);
    srv.status_override = 503;
    CHECK(get(0).result == platform::HttpResult::HttpError);
    srv.status_override = 0;
    cancel = true;
    CHECK(get(0).result == platform::HttpResult::Cancelled);
    cancel = false;
    // Nobody listens: offline.
    CHECK(platform::http_get("http://127.0.0.1:1/x", 0, {}, [](const void*, size_t) { return true; }, cancel).result ==
          platform::HttpResult::Offline);
}

static void test_runtime_tar_unpack() {
    const fs::path dir = fresh_dir("rt-tar");
    write_file(dir / "src/Top/cores/a.dll", "AAA");
    write_file(dir / "src/Top/cores/b.dll", "BBB");
    write_file(dir / "src/Top/readme.txt", "R");
    wchar_t sys[MAX_PATH] = {};
    GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring cmd = L"\"" + (fs::path(sys) / L"tar.exe").wstring() + L"\" -a -c -f \"" + (dir / "t.zip").wstring() + L"\" -C \"" +
                             (dir / "src").wstring() + L"\" Top";
    STARTUPINFOW si = {sizeof si};
    PROCESS_INFORMATION pi = {};
    std::wstring c = cmd;
    CHECK(CreateProcessW(NULL, c.data(), NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi));
    // A hard limit: a tar.exe that hangs is ended, never left behind.
    if (WaitForSingleObject(pi.hProcess, 30000) == WAIT_TIMEOUT) {
        printf("  FAIL tar.exe did not pack the test archive within 30 s; ended\n");
        g_failed++;
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 5000);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    std::atomic<bool> cancel{false};
    int ticks = 0;
    fs::create_directories(dir / "out");
    auto u = platform::unpack_archive(dir / "t.zip", dir / "out", 1, {"Top/cores/b.dll"}, cancel, [&] { ticks++; });
    CHECK(u.ok);
    CHECK(platform::read_text(dir / "out/cores/b.dll") == "BBB");
    CHECK(!fs::exists(dir / "out/cores/a.dll"));
    CHECK(!fs::exists(dir / "out/readme.txt"));
    fs::create_directories(dir / "all");
    u = platform::unpack_archive(dir / "t.zip", dir / "all", 1, {}, cancel);
    CHECK(u.ok && platform::read_text(dir / "all/readme.txt") == "R");
    // The time limit: with none left, tar.exe is ended and the unpacking fails.
    fs::create_directories(dir / "late");
    u = platform::unpack_archive(dir / "t.zip", dir / "late", 1, {}, cancel, {}, 0);
    CHECK(!u.ok && u.timed_out && !u.cancelled && u.detail.find("did not finish") != std::string::npos);
    write_file(dir / "broken.7z", "not an archive");
    u = platform::unpack_archive(dir / "broken.7z", dir / "all", 1, {}, cancel);
    CHECK(!u.ok && !u.detail.empty());
}
#endif

// With the real pinned archives in a folder: the whole offline install, then Check files.
static void test_runtime_real_folder() {
    if (runtime_archives_dir.empty() || runtime_work_dir.empty()) return;
    app::RuntimePins pins;
    std::string err;
    CHECK(app::parse_runtime_pins(platform::read_text(fs::path(games_json_path).parent_path() / "runtime.json"), &pins, &err));
    const fs::path root = platform::path_from_utf8(runtime_work_dir) / "retroarch";
    std::error_code ec;
    fs::remove_all(root, ec);
    app::RuntimeInstall::Hooks h;
    h.fetch = [](const std::string& url, uint64_t, const std::function<bool(const platform::HttpHead&)>&,
                 const std::function<bool(const void*, size_t)>&, const std::atomic<bool>&) {
        printf("  FAIL a network request for %s\n", url.c_str());
        g_failed++;
        return platform::HttpOutcome{platform::HttpResult::Offline, 0, "no network in this test"};
    };
    app::RuntimeInstall r(pins, app::RuntimePaths(root), h);
    r.probe();
    r.use_folder(platform::path_from_utf8(runtime_archives_dir));
    r.wait_idle();
    const auto s = r.status();
    if (s.state != RuntimeState::Ready) printf("  real folder install: state %d error %d %s: %s\n", (int)s.state, (int)s.error, s.part.c_str(), s.details.c_str());
    CHECK(s.state == RuntimeState::Ready);
    CHECK(platform::sha256_file(root / "retroarch.exe") == "81c11b6f24932bf7918f05eee8928035bff3887335fd2a081507c75e9d94d06a");
    r.check_files();
    r.wait_idle();
    CHECK(r.status().state == RuntimeState::Ready);
    printf("  installed %s from %s into %s\n", s.installed_name.c_str(), runtime_archives_dir.c_str(), platform::path_utf8(root).c_str());
}

static void test_runtime_real_download() {
    const char* where = std::getenv("PV_RUNTIME_DOWNLOAD_ROOT");
    if (!where || !*where) return;
    app::RuntimePins pins;
    std::string err;
    CHECK(app::parse_runtime_pins(platform::read_text(fs::path(games_json_path).parent_path() / "runtime.json"), &pins, &err));
    const fs::path root = platform::path_from_utf8(where) / "retroarch";
    std::error_code ec;
    fs::remove_all(root, ec);
    app::RuntimeInstall r(pins, app::RuntimePaths(root));
    r.probe();
    r.download();
    for (int i = 0; i < 600 && r.status().done < (20ull << 20); i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    r.pause();
    r.wait_idle();
    const auto paused = r.status();
    printf("  paused at %llu bytes (state %d)\n", (unsigned long long)paused.done, (int)paused.state);
    CHECK(paused.state == RuntimeState::Paused);
    const auto t0 = std::chrono::steady_clock::now();
    r.resume();
    r.wait_idle();
    const auto s = r.status();
    if (s.state != RuntimeState::Ready) printf("  real download: state %d error %d %s: %s\n", (int)s.state, (int)s.error, s.part.c_str(), s.details.c_str());
    CHECK(s.state == RuntimeState::Ready);
    printf("  downloaded and installed %s in %.0f s after resuming\n", s.installed_name.c_str(),
           std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
}
