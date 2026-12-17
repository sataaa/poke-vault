// A Nintendo 64 game in the game runtime (Mupen64Plus-Next): its loose ROM, the Transfer Pak
// cartridge beside it and its own save in the core's form.
//
// The core finds the Transfer Pak cartridge only next to its content, named after the content's
// full file name: <rom>.z64.gb (the Game Boy ROM) and <rom>.z64.sav (its save, written in place
// while the game runs). So each start gets a stage folder in its session folder: the N64 ROM and
// the Game Boy ROM as hard links into the loose ROM cache (unpacked once from the ROMs folder,
// under the same data root, so the links never cross volumes), and a copy of the save, which
// always exists: without it the core silently drops every write.
//
// The core keeps the game's own save as one .srm with every kind of cartridge memory in it;
// the library keeps only the FlashRAM, in the byte order the recompiled build wrote it.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "Catalogue.hpp"
#include "Paths.hpp"

namespace pv::app::n64 {

namespace fs = std::filesystem;

// The core's .srm: EEPROM, four Controller Paks, SRAM, FlashRAM.
constexpr size_t kSrmSize = 0x800 + 4 * 0x8000 + 0x8000 + 0x20000; // 296,960
constexpr size_t kFlashOffset = 0x800 + 4 * 0x8000 + 0x8000;
constexpr size_t kFlashSize = 0x20000;
constexpr size_t kControllerPakSize = 0x8000;
// What Stadium writes to a Game Boy cartridge's RAM each time it boots, without the player
// doing anything: the start of bank 0, outside every checksummed part of a Gen 1 save.
constexpr size_t kBootScratchEnd = 0x20;
// The size of a Game Boy save the stage always has, even an empty one.
constexpr size_t kCartSaveSize = 0x8000;

// The .srm the core loads, with `flash` (the library's form, empty: never saved) in it. The other
// memories are as the core leaves them unused: EEPROM and SRAM erased (0xFF), the four
// Controller Paks formatted as the core formats a new one.
std::vector<uint8_t> srm_from_flash(const std::vector<uint8_t>& flash);
// The library's form of the FlashRAM in a .srm. False when it is not one.
bool flash_from_srm(const std::vector<uint8_t>& srm, std::vector<uint8_t>* flash);
// A .srm whose FlashRAM is still erased while its EEPROM, Controller Paks or SRAM differ from how the
// core leaves them unused: the game saved somewhere other than the FlashRAM the library keeps.
bool saved_outside_flash(const std::vector<uint8_t>& srm);

// Whether Stadium changed a Game Boy save: any byte other than its boot scratch bytes. That is
// every checksummed part of a Gen 1 save (the main data and both box banks) and the Hall of Fame,
// which has no checksum but is the player's too. Two saves of different sizes always differ;
// one too short to have scratch bytes counts every byte.
bool cart_changed(const std::vector<uint8_t>& before, const std::vector<uint8_t>& after);

// The loose ROM cache: <root>\romcache\<sha1>.<extension of the ROM>.
fs::path rom_cache_dir(const DataPaths& paths);
fs::path cache_file(const DataPaths& paths, const RomSource& rom);
// Puts the ROM into the cache once (read from the ROMs folder, unpacked from its .zip, checked
// against its SHA-1) and reuses it afterwards, checked again each time. `*made` tells whether it
// was unpacked now. Only Nintendo 64 and Game Boy ROM extensions are cached.
bool rom_cache_extension(const std::string& lowercase_ext);
bool cache_rom(const DataPaths& paths, const RomSource& rom, fs::path* out, bool* made, std::string* err);

// The files of one start, all in <session>\stage\.
struct Stage {
    fs::path dir;
    fs::path content;   // <gameId>.z64: what RetroArch is given
    fs::path cart_rom;  // <content>.gb
    fs::path cart_save; // <content>.sav
    fs::path cart_note; // which library save the cartridge copy belongs to
};
Stage stage_plan(const fs::path& session_dir, const std::string& game_id);

// A hard link at `to` to `from`; a copy when the volume has no hard links. `*linked` says which.
bool link_or_copy(const fs::path& from, const fs::path& to, bool* linked, std::string* err);

// Whether `working` is a stage's copy of a Transfer Pak cartridge: the cart_save of stage_plan()
// for its session folder and game. The core
// reads and writes only its 32 KiB of RAM: a Gen 2 cartridge's clock block stays in the library and
// goes back unchanged, and no clock file is made for it.
bool staged_cart(const fs::path& working);

// The save id written beside a staged cartridge copy, or empty.
std::string staged_cart_save_id(const Stage& s);

} // namespace pv::app::n64
