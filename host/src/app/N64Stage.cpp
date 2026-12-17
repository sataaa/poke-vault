#include "N64Stage.hpp"

#include <algorithm>
#include <cctype>
#include <system_error>

#include "../platform/Fs.hpp"
#include "../platform/Sha1.hpp"
#include "../platform/Zip.hpp"

namespace pv::app::n64 {

namespace {

// The core keeps the FlashRAM as the cartridge holds it; the recompiled build, whose files the
// library keeps, as 32-bit words in the PC's order. The same swap goes both ways.
void swap_words(const uint8_t* in, uint8_t* out, size_t n) {
    for (size_t i = 0; i + 3 < n; i += 4) {
        out[i] = in[i + 3];
        out[i + 1] = in[i + 2];
        out[i + 2] = in[i + 1];
        out[i + 3] = in[i];
    }
}

// A Controller Pak as the core formats a new one: four copies of the ID block in page 0, the
// index table and its copy in pages 1 and 2 (every note page free), the rest zero.
void format_controller_pak(uint8_t* pak) {
    std::fill(pak, pak + kControllerPakSize, 0x00);
    static const uint8_t id_tail[8] = {0x00, 0x01, 0x01, 0x00, 0x01, 0x01, 0xFE, 0xF1};
    for (size_t block : {0x20, 0x60, 0x80, 0xC0}) std::copy(id_tail, id_tail + 8, pak + block + 0x18);
    for (size_t table : {0x100, 0x200}) {
        pak[table + 1] = 0x71; // the table's checksum
        for (size_t page = 5; page < 128; page++) pak[table + page * 2 + 1] = 0x03; // free
    }
}

} // namespace

std::vector<uint8_t> srm_from_flash(const std::vector<uint8_t>& flash) {
    std::vector<uint8_t> srm(kSrmSize, 0x00);
    std::fill(srm.begin(), srm.begin() + 0x800, 0xFF);                        // EEPROM, unused
    for (size_t pak = 0; pak < 4; pak++) format_controller_pak(srm.data() + 0x800 + pak * kControllerPakSize); // unused
    std::fill(srm.begin() + 0x800 + 4 * 0x8000, srm.begin() + kFlashOffset, 0xFF); // SRAM, unused
    std::fill(srm.begin() + kFlashOffset, srm.end(), 0xFF);                    // erased FlashRAM
    if (flash.size() == kFlashSize) swap_words(flash.data(), srm.data() + kFlashOffset, kFlashSize);
    return srm;
}

bool flash_from_srm(const std::vector<uint8_t>& srm, std::vector<uint8_t>* flash) {
    if (srm.size() != kSrmSize) return false;
    flash->assign(kFlashSize, 0);
    swap_words(srm.data() + kFlashOffset, flash->data(), kFlashSize);
    return true;
}

bool saved_outside_flash(const std::vector<uint8_t>& srm) {
    if (srm.size() != kSrmSize) return false;
    if (!std::all_of(srm.begin() + kFlashOffset, srm.end(), [](uint8_t b) { return b == 0xFF; })) return false;
    const std::vector<uint8_t> unused = srm_from_flash({});
    return !std::equal(srm.begin(), srm.begin() + kFlashOffset, unused.begin());
}

bool cart_changed(const std::vector<uint8_t>& before, const std::vector<uint8_t>& after) {
    if (before.size() != after.size()) return true;
    if (before.size() <= kBootScratchEnd) return before != after; // not a cartridge's RAM: every byte counts
    return !std::equal(before.begin() + kBootScratchEnd, before.end(), after.begin() + kBootScratchEnd);
}

fs::path rom_cache_dir(const DataPaths& paths) { return paths.root / "romcache"; }

fs::path cache_file(const DataPaths& paths, const RomSource& rom) {
    const std::string name = rom.inner.empty() ? platform::path_utf8(rom.file.filename()) : rom.inner;
    std::string ext = platform::path_utf8(platform::path_from_utf8(name).extension());
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    return rom_cache_dir(paths) / platform::path_from_utf8(rom.sha1 + ext);
}

bool rom_cache_extension(const std::string& ext) {
    for (const char* known : {".z64", ".n64", ".v64", ".gb", ".gbc", ".sgb"})
        if (ext == known) return true;
    return false;
}

bool cache_rom(const DataPaths& paths, const RomSource& rom, fs::path* out, bool* made, std::string* err) {
    *made = false;
    if (rom.sha1.size() != 40) {
        *err = "the ROM " + platform::path_utf8(rom.file) + " has no known SHA-1";
        return false;
    }
    const fs::path target = cache_file(paths, rom);
    if (!rom_cache_extension(platform::path_utf8(target.extension()))) {
        *err = platform::path_utf8(target.filename()) + " is no Nintendo 64 or Game Boy ROM";
        return false;
    }
    // An entry is used only when it is still that dump (about 0.1 s for Stadium's 32 MiB). One that
    // is not, and cannot be replaced because a running game holds it, makes way for another name.
    std::error_code ec;
    auto good = [&](const fs::path& f) {
        bool ok = false;
        if (!fs::is_regular_file(f, ec)) return false;
        const std::vector<uint8_t> have = platform::read_bytes(f, &ok);
        return ok && platform::sha1_hex(have.data(), have.size()) == rom.sha1;
    };
    std::vector<fs::path> names = {target};
    for (int n = 2; n <= 4; n++) {
        fs::path alt = target;
        alt.replace_filename(platform::path_from_utf8(rom.sha1 + "-" + std::to_string(n) + platform::path_utf8(target.extension())));
        names.push_back(alt);
    }
    for (const fs::path& f : names)
        if (good(f)) {
            *out = f;
            return true;
        }
    std::vector<uint8_t> bytes;
    if (rom.inner.empty()) {
        bool ok = false;
        bytes = platform::read_bytes(rom.file, &ok);
        if (!ok) {
            *err = "cannot read " + platform::path_utf8(rom.file);
            return false;
        }
    } else if (!platform::zip_read_file(rom.file, rom.inner, 256ull << 20, &bytes, err)) {
        return false;
    }
    if (platform::sha1_hex(bytes.data(), bytes.size()) != rom.sha1) {
        *err = platform::path_utf8(rom.file) + " is not the dump it was when the ROMs folder was looked through";
        return false;
    }
    fs::create_directories(target.parent_path(), ec);
    if (ec) {
        *err = "cannot create " + platform::path_utf8(target.parent_path()) + ": " + ec.message();
        return false;
    }
    // Written under a temporary name and put in place in one step: an entry is never removed
    // before its replacement is whole.
    std::string why;
    for (const fs::path& f : names) {
        why.clear();
        if (platform::write_file_atomic(f, bytes.data(), bytes.size(), &why) && good(f)) {
            *out = f;
            *made = true;
            return true;
        }
    }
    *err = "cannot put " + platform::path_utf8(target.filename()) + " into " + platform::path_utf8(target.parent_path()) + ": " + why;
    return false;
}

Stage stage_plan(const fs::path& session_dir, const std::string& game_id) {
    Stage s;
    s.dir = session_dir / "stage";
    s.content = s.dir / platform::path_from_utf8(game_id + ".z64");
    s.cart_rom = s.content;
    s.cart_rom += ".gb";
    s.cart_save = s.content;
    s.cart_save += ".sav";
    s.cart_note = s.dir / "cart.txt";
    return s;
}

bool link_or_copy(const fs::path& from, const fs::path& to, bool* linked, std::string* err) {
    std::error_code ec;
    fs::remove(to, ec);
    fs::create_hard_link(from, to, ec);
    if (!ec) {
        *linked = true;
        return true;
    }
    const std::string why = ec.message();
    ec.clear();
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        *err = "cannot link or copy " + platform::path_utf8(from) + " to " + platform::path_utf8(to) + ": " + why + "; " +
               ec.message();
        return false;
    }
    *linked = false;
    return true;
}

bool staged_cart(const fs::path& working) {
    // Made by stage_plan itself, so the two cannot drift apart: <session>\stage\<gameId>.z64.sav.
    const fs::path session = working.parent_path().parent_path();
    const std::string game = platform::path_utf8(working.stem().stem());
    return !game.empty() && !session.empty() && working == stage_plan(session, game).cart_save;
}

std::string staged_cart_save_id(const Stage& s) {
    std::string id = platform::read_text(s.cart_note);
    while (!id.empty() && (id.back() == '\n' || id.back() == '\r' || id.back() == ' ')) id.pop_back();
    return id;
}

} // namespace pv::app::n64
