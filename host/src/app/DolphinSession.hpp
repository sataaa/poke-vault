// A GameCube game's session folder for the official Dolphin: the user folder it gets with -u
// (so the player's own Dolphin settings are never read or written), every config file in it,
// the memory card folder and the Game Boy Advance save in port 2. Plain text and paths only;
// the process lives in platform/DolphinProcess.
//
// Every file is written before Dolphin starts, so nothing waits on a first-run question:
// analytics off and asked, no update track, no Discord, no covers, no hotkeys at all, no
// network device in any slot, the built-in Game Boy Advance (SI device 13, never the TCP one,
// 5, which listens), single core (RetroAchievements needs dual core off), no cheats.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Catalogue.hpp"
#include "InputMap.hpp"
#include "RetroArchConfig.hpp"

namespace pv::app::dolphin {

namespace fs = std::filesystem;

// Colosseum, XD and Box link with a Game Boy Advance only through the GameCube's controller port 2.
constexpr int kGbaPort = 2;
// SI devices: the standard controller, nothing, the built-in Game Boy Advance.
constexpr int kSiController = 6, kSiNone = 0, kSiIntegratedGba = 13, kSiTcpGba = 5;
// Qt window flags for the Game Boy Advance window: a frameless tool window (no taskbar button).
constexpr int kGbaWindowFlags = 0x80B;

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
};

// The cartridge in the Game Boy Advance in port 2: its ROM read in place from the ROMs folder,
// the player's BIOS (copied into the session) and where its screen goes.
struct GbaSlot {
    fs::path rom;
    Rect rect;
};

struct SessionConfig {
    fs::path user;                // <session>\User: Dolphin's -u
    int volume = 100;             // Dolphin's own level; Windows' mixer follows the app
    bool muted = false;
    Rect tv;                      // where the TV picture opens (client area, screen pixels)
    std::optional<GbaSlot> gba;   // port 2's Game Boy Advance
    std::array<int, kGbButtonCount> keys{}; // the player's keys (virtual-key codes, 0: none): A, B, Select, Start, Right, Left, Up, Down
    int controller_index = -1;    // an XInput controller for the GameCube pad too, -1: keyboard only
    std::optional<SessionAccount> account; // achievements on (never with `muted` in a check run)
};

fs::path config_dir(const fs::path& user);
fs::path memcard_dir(const fs::path& user);   // GC\memcard: one .gci per game
fs::path gba_saves_dir(const fs::path& user); // GBA\Saves
fs::path gba_bios_file(const fs::path& user); // GBA\gba_bios.bin (where Dolphin looks)
fs::path achievements_file(const fs::path& user);
// The Game Boy Advance save Dolphin opens for `rom` in port 2: "<ROM file name without extension>-2.sav".
std::string gba_save_name(const fs::path& rom);

// The files (name -> text), as written into Config\.
std::string dolphin_ini(const SessionConfig& c);
std::string qt_ini(const SessionConfig& c);
std::string gcpad_ini(const SessionConfig& c);
std::string gba_ini(const SessionConfig& c);
std::string hotkeys_ini(const SessionConfig& c);
std::string dsu_client_ini();
std::string achievements_ini(const SessionConfig& c);

// Writes the user folder: Config\ with every file above, the memory card and Game Boy Advance
// save folders. False with the reason.
bool write_session(const SessionConfig& c, std::string* err);

// The account in the session's RetroAchievements.ini while Dolphin runs. Dolphin reads its settings
// once, as it starts, and signs in with the token it holds from then on: the file needs no token
// once the game runs. Dolphin still writes the file back whenever it saves its settings (as it
// closes, and seldom while it runs), each time with the token: every look after a change to the
// file takes the account out again (the name and token lines, as scrub_config_text). A look at an
// unchanged file reads nothing.
class AccountWatch {
public:
    enum class Look {
        Clean,     // the file holds no account (or is not there)
        Scrubbed,  // it held the account and no longer does
        Failed,    // it holds the account and could not be rewritten: tried again, ever more slowly
    };
    explicit AccountWatch(fs::path user) : m_file(achievements_file(user)) {}
    // `now_ms`: a steady clock. After a failure the file is tried again only once kRetryFirstMs have
    // passed, then twice that, up to kRetryMostMs; a look before then is Failed without touching it.
    Look look(int64_t now_ms, std::string* err = nullptr);
    int scrubs() const { return m_scrubs; }
    // How long the file has held the account without being rewritten (0 while it does not).
    int64_t failing_ms(int64_t now_ms) const { return m_failing_since < 0 ? 0 : now_ms - m_failing_since; }
    static constexpr int64_t kRetryFirstMs = 200, kRetryMostMs = 5000;
    // How the file is rewritten (a test puts a failing one in).
    std::function<bool(const fs::path&, const std::string&, std::string*)> write = platform_write;

private:
    static bool platform_write(const fs::path& f, const std::string& text, std::string* err);
    fs::path m_file;
    int64_t m_failing_since = -1, m_retry_at = 0, m_retry_gap = 0;
    bool m_seen = false; // m_time and m_size are the file as last seen without the account
    fs::file_time_type m_time{};
    uintmax_t m_size = 0;
    int m_scrubs = 0;
};

// Qt's saved window geometry (QWidget::saveGeometry, version 3) for a window whose client area
// is `client`, as a Qt.ini value ("@ByteArray(...)").
std::string qt_geometry(const Rect& client, int caption, int screen_width);

// Dolphin's name of a keyboard key (DirectInput's: "X", "RETURN", "NUMPAD8"), empty for one it has none for.
std::string key_name(int vk);
// The keys of each pad as Dolphin's names: the GameCube pad (port 1) and the Game Boy Advance.
// Never one key in both.
std::vector<std::string> gc_pad_keys(const SessionConfig& c);
std::vector<std::string> gba_pad_keys(const SessionConfig& c);
// The same with each control's virtual-key code (0: no key) and its controller control (Dolphin's
// XInput name, "Button A"; empty for the Game Boy Advance, which only has keys).
struct PadBinding {
    std::string control; // "Buttons/A"
    int vk = 0;
    std::string pad;
};
std::vector<PadBinding> gc_pad_bindings(const SessionConfig& c);
std::vector<PadBinding> gba_pad_bindings(const SessionConfig& c);

// A memory card file (.gci): its game code ("GC6E"), maker ("01") and the name Dolphin keeps it
// under in a memory card folder ("01-GC6E-pokemon_colosseum.gci"). Empty for a file too short.
std::string gci_game_code(const std::vector<uint8_t>& gci);
std::string gci_maker(const std::vector<uint8_t>& gci);
std::string gci_file_name(const std::vector<uint8_t>& gci);
// The .gci files in a memory card folder that belong to the disc `disc_id` ("GC6E01": game code
// "GC6E", maker "01"), sorted by name.
std::vector<fs::path> game_gci_files(const fs::path& memcard, const std::string& disc_id);

// A memory card file whose block count (big-endian at 0x38) matches its length: 64 header
// bytes and 8 KiB per block.
bool gci_whole(const std::vector<uint8_t>& gci);
// A whole memory card file of the disc `disc_id` (its game code and maker in the header).
bool gci_fits_disc(const std::vector<uint8_t>& gci, const std::string& disc_id);

// After Dolphin has ended, however it ended: the memory card file it wrote for the disc becomes
// the working copy. Of the disc's .gci files in `memcard`, only those that differ from `before`
// (the working copy as the session began, empty when there was none) count; the newest of them
// (by time written, `working` itself first on a tie) is copied over `working` through a temporary
// file and checked by size and SHA-256.
struct GciAdoption {
    enum class Result {
        Unchanged, // no file of the disc differs from `before`
        InPlace,   // the newest changed file is `working` itself
        Adopted,   // copied over `working` and checked
        Failed,    // the copy failed or does not match: `error` says why
    } result = Result::Unchanged;
    fs::path from;
    std::string error;
};
GciAdoption adopt_gci(const fs::path& memcard, const std::string& disc_id, const fs::path& working, const std::vector<uint8_t>& before);

// The discs whose memory card file a game takes: the disc on the shelf (its game ID), or every disc
// of the game when its ID is not known.
std::vector<std::string> save_disc_ids(const InstalledGame& g);
// The name a memory card file is exported under: Dolphin's own name for it ("01-GC6E-pokemon_colosseum.gci"),
// which Dolphin and memory card managers read, else `fallback` with ".gci".
std::string gci_export_name(const std::vector<uint8_t>& gci, const std::string& fallback);
// What a memory card file says about itself: its blocks, the game's comment (printable ASCII only)
// and when it was last written ("YYYY-MM-DD HH:MM", from the header's seconds since 2000).
struct GciInfo {
    bool whole = false;
    int blocks = 0;
    std::string comment, modified;
};
GciInfo gci_info(const std::vector<uint8_t>& gci);

// Colosseum, XD and Box trade or deposit only with a Game Boy Advance game saved inside a Pokémon
// Center. Before such a game starts with a Game Boy Advance in port 2 the player is reminded,
// unless they asked not to be again (`dont_show`).
bool center_reminder(const CatalogGame& gc_game, bool gba_in_port, bool dont_show);

// The key Dolphin's "GBA Core/Reset" hotkey is bound to in the session: F13 (on no usual keyboard,
// so no player presses it by chance), or the first of F14-F24 none of the player's keys is; 0 when
// all are taken. The host sends it to restart the Game Boy Advance. Pads never get F13-F24
// (key_name has no name for them).
constexpr int kGbaResetKey = 0x7C; // VK_F13
int gba_reset_key(const SessionConfig& c);
// One controller plays the TV or the Game Boy Advance in port 2, never both: Dolphin reads it for the
// GameCube pad while either window is in front, so with a Game Boy Advance each of its controls there
// counts only while this key is up. The host holds the key while the Game Boy Advance has the
// controller. F13-F15, the first that is neither the reset's nor the player's; 0: none is free.
int pad_guard_key(const SessionConfig& c);
// The Game Boy Advance's keys: A, B, Select, Start, Right, Left, Up, Down, L, R (0: none).
std::array<int, 10> gba_keys(const std::array<int, kGbButtonCount>& player);
std::string reset_key_name(int vk); // "F13".."F24", empty for any other key

} // namespace pv::app::dolphin
