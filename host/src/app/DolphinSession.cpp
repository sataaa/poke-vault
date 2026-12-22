#include "DolphinSession.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>

#include "../platform/Fs.hpp"
#include "Achievements.hpp"
#include "SaveLibrary.hpp"
#include "../platform/Sha256.hpp"

namespace pv::app::dolphin {

using platform::path_utf8;

namespace {

// Qt.ini values and paths go in as they are: Dolphin reads them up to the line's end.
std::string line(const std::string& key, const std::string& value) { return key + " = " + value + "\n"; }

std::string quoted(const std::string& name) { return "`" + name + "`"; }

// A keyboard key, or the keyboard key and a controller's control, as one Dolphin expression.
std::string binding(const SessionConfig& c, const std::string& key, const char* pad) {
    if (c.controller_index < 0) return key.empty() ? std::string() : quoted(key);
    std::string out = pad ? quoted(pad) : std::string();
    if (const int guard = c.gba ? pad_guard_key(c) : 0; guard && pad)
        out = "(" + out + " & !" + quoted("DInput/0/Keyboard Mouse:" + reset_key_name(guard)) + ")";
    if (!key.empty()) out += (out.empty() ? "" : " | ") + quoted("DInput/0/Keyboard Mouse:" + key);
    return out;
}

struct PadLine {
    const char* control; // "Buttons/A"
    std::string key;     // Dolphin's key name, empty: none
    const char* pad;     // the controller's control, null: none
    int vk = 0;          // the key's virtual-key code, 0: none
};

PadLine pad_line(const char* control, int vk, const char* pad) {
    const std::string name = vk ? key_name(vk) : std::string();
    return {control, name, pad, name.empty() ? 0 : vk};
}

// The GameCube pad: the player's keys for A, B, Start and the stick (Select as Z), Dolphin's own
// keyboard layout for the other buttons where no key of the player's is taken.
std::vector<PadLine> gc_lines(const SessionConfig& c) {
    auto player = [&](GbButton b) { return c.keys[(size_t)b]; };
    std::set<std::string> taken;
    for (int b = 0; b < kGbButtonCount; b++)
        if (!key_name(c.keys[(size_t)b]).empty()) taken.insert(key_name(c.keys[(size_t)b]));
    auto extra = [&](char k) { return taken.count(std::string(1, k)) ? 0 : (int)k; };
    const int z = key_name(player(GbButton::Select)).empty() ? extra('D') : player(GbButton::Select);
    return {
        pad_line("Buttons/A", player(GbButton::A), "Button A"),
        pad_line("Buttons/B", player(GbButton::B), "Button B"),
        pad_line("Buttons/X", extra('C'), "Button X"),
        pad_line("Buttons/Y", extra('S'), "Button Y"),
        pad_line("Buttons/Z", z, "Shoulder R"),
        pad_line("Buttons/Start", player(GbButton::Start), "Start"),
        pad_line("Main Stick/Up", player(GbButton::Up), "Left Y+"),
        pad_line("Main Stick/Down", player(GbButton::Down), "Left Y-"),
        pad_line("Main Stick/Left", player(GbButton::Left), "Left X-"),
        pad_line("Main Stick/Right", player(GbButton::Right), "Left X+"),
        pad_line("C-Stick/Up", extra('I'), "Right Y+"),
        pad_line("C-Stick/Down", extra('K'), "Right Y-"),
        pad_line("C-Stick/Left", extra('J'), "Right X-"),
        pad_line("C-Stick/Right", extra('L'), "Right X+"),
        pad_line("Triggers/L", extra('Q'), "Trigger L"),
        pad_line("Triggers/R", extra('W'), "Trigger R"),
        pad_line("D-Pad/Up", extra('T'), "Pad N"),
        pad_line("D-Pad/Down", extra('G'), "Pad S"),
        pad_line("D-Pad/Left", extra('F'), "Pad W"),
        pad_line("D-Pad/Right", extra('H'), "Pad E"),
    };
}

// The Game Boy Advance: a key set of its own, apart from every GameCube key.
std::vector<PadLine> gba_lines(const SessionConfig& c) {
    std::set<std::string> taken;
    for (const PadLine& l : gc_lines(c))
        if (!l.key.empty()) taken.insert(l.key);
    auto own = [&](int vk) { return taken.count(key_name(vk)) ? 0 : vk; };
    return {
        pad_line("Buttons/A", own('M'), nullptr),       pad_line("Buttons/B", own('N'), nullptr),
        pad_line("Buttons/L", own('Y'), nullptr),       pad_line("Buttons/R", own('U'), nullptr),
        pad_line("Buttons/SELECT", own('O'), nullptr),  pad_line("Buttons/START", own('P'), nullptr),
        pad_line("D-Pad/Up", own(0x68), nullptr),       pad_line("D-Pad/Down", own(0x65), nullptr),
        pad_line("D-Pad/Left", own(0x64), nullptr),     pad_line("D-Pad/Right", own(0x66), nullptr),
    };
}

std::string rect_bytes(int l, int t, int r, int b) {
    std::string s;
    for (int v : {l, t, r, b})
        for (int i = 3; i >= 0; i--) s.push_back((char)(((uint32_t)v >> (i * 8)) & 0xFF));
    return s;
}

} // namespace

fs::path config_dir(const fs::path& user) { return user / "Config"; }
fs::path memcard_dir(const fs::path& user) { return user / "GC" / "memcard"; }
fs::path gba_saves_dir(const fs::path& user) { return user / "GBA" / "Saves"; }
fs::path gba_bios_file(const fs::path& user) { return user / "GBA" / "gba_bios.bin"; }
fs::path achievements_file(const fs::path& user) { return config_dir(user) / "RetroAchievements.ini"; }

std::string gba_save_name(const fs::path& rom) { return path_utf8(rom.stem()) + "-" + std::to_string(kGbaPort) + ".sav"; }

std::string key_name(int vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, (char)vk);
    if (vk >= 0x60 && vk <= 0x69) return "NUMPAD" + std::to_string(vk - 0x60);
    if (vk >= 0x70 && vk <= 0x7B) return "F" + std::to_string(vk - 0x70 + 1); // F1-F12: F13-F24 are the reset key's
    switch (vk) {
    case 0x08: return "BACK";
    case 0x09: return "TAB";
    case 0x0D: return "RETURN";
    case 0x10: return "LSHIFT";
    case 0x11: return "LCONTROL";
    case 0x20: return "SPACE";
    case 0x21: return "PRIOR";
    case 0x22: return "NEXT";
    case 0x23: return "END";
    case 0x24: return "HOME";
    case 0x25: return "LEFT";
    case 0x26: return "UP";
    case 0x27: return "RIGHT";
    case 0x28: return "DOWN";
    case 0x2D: return "INSERT";
    case 0x2E: return "DELETE";
    case 0x6A: return "MULTIPLY";
    case 0x6B: return "ADD";
    case 0x6D: return "SUBTRACT";
    case 0x6E: return "DECIMAL";
    case 0x6F: return "DIVIDE";
    case 0xA0: return "LSHIFT";
    case 0xA1: return "RSHIFT";
    case 0xA2: return "LCONTROL";
    case 0xA3: return "RCONTROL";
    case 0xBA: return "SEMICOLON";
    case 0xBB: return "EQUALS";
    case 0xBC: return "COMMA";
    case 0xBD: return "MINUS";
    case 0xBE: return "PERIOD";
    case 0xBF: return "SLASH";
    case 0xC0: return "GRAVE";
    case 0xDB: return "LBRACKET";
    case 0xDC: return "BACKSLASH";
    case 0xDD: return "RBRACKET";
    case 0xDE: return "APOSTROPHE";
    default: return "";
    }
}

std::vector<std::string> gc_pad_keys(const SessionConfig& c) {
    std::vector<std::string> out;
    for (const PadLine& l : gc_lines(c))
        if (!l.key.empty()) out.push_back(l.key);
    return out;
}

std::vector<PadBinding> gc_pad_bindings(const SessionConfig& c) {
    std::vector<PadBinding> out;
    for (const PadLine& l : gc_lines(c)) out.push_back({l.control, l.vk, l.pad ? l.pad : ""});
    return out;
}

std::vector<PadBinding> gba_pad_bindings(const SessionConfig& c) {
    std::vector<PadBinding> out;
    for (const PadLine& l : gba_lines(c)) out.push_back({l.control, l.vk, ""});
    return out;
}

std::vector<std::string> gba_pad_keys(const SessionConfig& c) {
    std::vector<std::string> out;
    for (const PadLine& l : gba_lines(c))
        if (!l.key.empty()) out.push_back(l.key);
    return out;
}

std::string dolphin_ini(const SessionConfig& c) {
    const fs::path user = c.user;
    std::string s;
    s += "[Analytics]\n" + line("Enabled", "False") + line("PermissionAsked", "True");
    s += "[AutoUpdate]\n" + line("UpdateTrack", "") + line("HashOverride", "");
    s += "[General]\n" + line("UseDiscordPresence", "False") + line("UseGameCovers", "False") + line("ISOPaths", "0");
    s += "[Interface]\n" + line("ConfirmStop", "False") + line("UsePanicHandlers", "False") + line("OnScreenDisplayMessages", "False") +
         line("DebugModeEnabled", "False") + line("PauseOnFocusLost", "False");
    s += "[Display]\n" + line("Fullscreen", "False") + line("RenderToMain", "False") + line("KeepWindowOnTop", "False") +
         line("RenderWindowAutoSize", "False");
    s += "[Core]\n" + line("CPUThread", "False") + line("EnableCheats", "False") + line("SkipIPL", "True");
    for (int port = 1; port <= 4; port++) {
        const int device = port == 1 ? kSiController : port == kGbaPort && c.gba ? kSiIntegratedGba : kSiNone;
        s += line("SIDevice" + std::to_string(port - 1), std::to_string(device));
    }
    s += line("SlotA", "8") + line("SlotB", "255") + line("SerialPort1", "255");
    s += line("GCIFolderAPathOverride", path_utf8(memcard_dir(user)));
    s += "[DSP]\n" + line("Muted", c.muted ? "True" : "False") + line("Volume", std::to_string(std::clamp(c.volume, 0, 100)));
    s += "[GBA]\n" + line("BIOS", c.gba ? path_utf8(gba_bios_file(user)) : std::string());
    for (int port = 1; port <= 4; port++) s += line("Rom" + std::to_string(port), port == kGbaPort && c.gba ? path_utf8(c.gba->rom) : std::string());
    s += line("SavesPath", path_utf8(gba_saves_dir(user))) + line("SavesInRomPath", "False");
    s += "[Input]\n" + line("BackgroundInput", "False");
    return s;
}

std::string qt_geometry(const Rect& client, int caption, int screen_width) {
    const int l = client.x, t = client.y, r = client.x + client.w - 1, b = client.y + client.h - 1;
    std::string blob;
    for (uint32_t v : {0x1D9D0CBu}) // magic
        for (int i = 3; i >= 0; i--) blob.push_back((char)((v >> (i * 8)) & 0xFF));
    blob += std::string("\0\3\0\0", 4); // version 3.0
    blob += rect_bytes(l, t - caption, r, b); // frame
    blob += rect_bytes(l, t, r, b);           // normal
    blob += std::string("\0\0\0\0", 4);       // screen 0
    blob += std::string("\0\0", 2);           // not maximised, not full screen
    for (int i = 3; i >= 0; i--) blob.push_back((char)(((uint32_t)screen_width >> (i * 8)) & 0xFF));
    blob += rect_bytes(l, t, r, b); // restored
    // Every byte escaped, so no literal can be read as part of a hex escape.
    std::string out = "@ByteArray(";
    char hex[8];
    for (unsigned char ch : blob) {
        if (ch == 0) {
            out += "\\0";
        } else {
            std::snprintf(hex, sizeof hex, "\\x%x", ch);
            out += hex;
        }
    }
    return out + ")";
}

std::string qt_ini(const SessionConfig& c) {
    constexpr int kCaption = 31, kScreenWidth = 1920;
    std::string s = "[renderwidget]\ngeometry=" + qt_geometry(c.tv, kCaption, kScreenWidth) + "\n\n[gbawidget]\n";
    for (int port = 1; port <= 4; port++) s += "flags" + std::to_string(port) + "=" + std::to_string(kGbaWindowFlags) + "\n";
    if (c.gba) s += "geometry" + std::to_string(kGbaPort) + "=" + qt_geometry(c.gba->rect, 0, kScreenWidth) + "\n";
    return s;
}

std::string gcpad_ini(const SessionConfig& c) {
    const std::string device = c.controller_index >= 0 ? "XInput/" + std::to_string(c.controller_index) + "/Gamepad" : "DInput/0/Keyboard Mouse";
    std::string s = "[GCPad1]\n" + line("Device", device);
    for (const PadLine& l : gc_lines(c)) {
        const std::string b = binding(c, l.key, l.pad);
        if (!b.empty()) s += line(l.control, b);
    }
    for (int port = 2; port <= 4; port++) s += "[GCPad" + std::to_string(port) + "]\n" + line("Device", "DInput/0/Keyboard Mouse");
    return s;
}

std::string gba_ini(const SessionConfig& c) {
    std::string s;
    for (int port = 1; port <= 4; port++) {
        s += "[GBA" + std::to_string(port) + "]\n" + line("Device", "DInput/0/Keyboard Mouse");
        if (port != kGbaPort) continue; // the other ports have no Game Boy Advance and get no keys
        for (const PadLine& l : gba_lines(c))
            if (!l.key.empty()) s += line(l.control, quoted(l.key));
    }
    return s;
}

int gba_reset_key(const SessionConfig& c) {
    for (int vk = kGbaResetKey; vk <= 0x87; vk++)
        if (std::find(c.keys.begin(), c.keys.end(), vk) == c.keys.end()) return vk;
    return 0;
}

int pad_guard_key(const SessionConfig& c) {
    for (int vk = kGbaResetKey; vk <= kGbaResetKey + 2; vk++)
        if (vk != gba_reset_key(c) && std::find(c.keys.begin(), c.keys.end(), vk) == c.keys.end()) return vk;
    return 0;
}

std::array<int, 10> gba_keys(const std::array<int, kGbButtonCount>& player) {
    SessionConfig c;
    c.keys = player;
    std::array<int, 10> out{};
    const char* order[] = {"Buttons/A", "Buttons/B", "Buttons/SELECT", "Buttons/START", "D-Pad/Right", "D-Pad/Left", "D-Pad/Up", "D-Pad/Down", "Buttons/L", "Buttons/R"};
    for (const PadLine& l : gba_lines(c))
        for (size_t i = 0; i < out.size(); i++)
            if (std::string(l.control) == order[i]) out[i] = l.vk;
    return out;
}

std::string reset_key_name(int vk) { return vk >= 0x7C && vk <= 0x87 ? "F" + std::to_string(vk - 0x70 + 1) : std::string(); }

std::string hotkeys_ini(const SessionConfig& c) {
    // Only the Game Boy Advance's reset, on a key no usual keyboard has (F13, or the first of F14-F24
    // the player's keys leave free): the host's "Restart the Game Boy Advance" sends it to the Game
    // Boy Advance window. Every other hotkey stays unbound.
    const std::string reset = reset_key_name(gba_reset_key(c));
    return "[Hotkeys]\n" + line("Device", "DInput/0/Keyboard Mouse") + (reset.empty() ? std::string() : line("GBA Core/Reset", quoted(reset)));
}

std::string dsu_client_ini() { return "[Server]\n" + line("Enabled", "False") + line("Entries", ""); }

std::string achievements_ini(const SessionConfig& c) {
    const bool on = c.account && c.account->achievements() && !c.account->user.empty() && !c.account->token.empty();
    std::string s = "[Achievements]\n" + line("Enabled", on ? "True" : "False") +
                    line("HardcoreEnabled", on && c.account->hardcore ? "True" : "False");
    if (on) s += line("Username", c.account->user) + line("ApiToken", c.account->token);
    s += line("UnofficialEnabled", "False") + line("EncoreEnabled", "False") + line("SpectatorEnabled", "False") +
         line("DiscordPresenceEnabled", "False");
    return s;
}

bool write_session(const SessionConfig& c, std::string* err) {
    std::error_code ec;
    for (const fs::path& d : {config_dir(c.user), memcard_dir(c.user), gba_saves_dir(c.user)}) {
        fs::create_directories(d, ec);
        if (ec) {
            *err = "cannot create " + path_utf8(d) + ": " + ec.message();
            return false;
        }
    }
    const std::pair<const char*, std::string> files[] = {
        {"Dolphin.ini", dolphin_ini(c)},   {"Qt.ini", qt_ini(c)},          {"GCPadNew.ini", gcpad_ini(c)},
        {"GBA.ini", gba_ini(c)},           {"Hotkeys.ini", hotkeys_ini(c)}, {"DSUClient.ini", dsu_client_ini()},
        {"RetroAchievements.ini", achievements_ini(c)},
    };
    for (const auto& [name, text] : files)
        if (!platform::write_text_atomic(config_dir(c.user) / name, text, err)) return false;
    return true;
}

bool AccountWatch::platform_write(const fs::path& f, const std::string& text, std::string* err) {
    return platform::write_text_atomic(f, text, err);
}

AccountWatch::Look AccountWatch::look(int64_t now_ms, std::string* err) {
    if (m_failing_since >= 0 && now_ms < m_retry_at) return Look::Failed; // backing off
    auto failed = [&](const std::string& why) {
        m_seen = false;
        if (m_failing_since < 0) m_failing_since = now_ms;
        m_retry_gap = m_retry_gap ? std::min(m_retry_gap * 2, kRetryMostMs) : kRetryFirstMs;
        m_retry_at = now_ms + m_retry_gap;
        if (err) *err = path_utf8(m_file) + ": " + why;
        return Look::Failed;
    };
    auto clean = [&] {
        m_failing_since = -1;
        m_retry_gap = 0;
    };
    std::error_code ec;
    const fs::file_time_type time = fs::last_write_time(m_file, ec);
    if (ec) {
        m_seen = false;
        clean();
        return Look::Clean; // not there (Dolphin may be between writing and renaming it): nothing in it
    }
    const uintmax_t size = fs::file_size(m_file, ec);
    if (!ec && m_seen && time == m_time && size == m_size) return Look::Clean;
    bool read = false;
    const std::vector<uint8_t> bytes = platform::read_bytes(m_file, &read);
    if (!read) return failed("cannot be read");
    std::string text(bytes.begin(), bytes.end());
    Look out = Look::Clean;
    if (cheevos::config_holds_account(text)) {
        std::string werr;
        const bool ok = write(m_file, cheevos::scrub_config_text(text), &werr);
        cheevos::wipe(text);
        if (!ok) return failed(werr.empty() ? "cannot be rewritten" : werr);
        m_scrubs++;
        out = Look::Scrubbed;
    }
    cheevos::wipe(text);
    clean();
    m_time = fs::last_write_time(m_file, ec);
    m_size = ec ? 0 : fs::file_size(m_file, ec);
    m_seen = !ec;
    return out;
}

std::string gci_game_code(const std::vector<uint8_t>& gci) { return gci.size() < 64 ? std::string() : std::string((const char*)gci.data(), 4); }

std::string gci_maker(const std::vector<uint8_t>& gci) { return gci.size() < 64 ? std::string() : std::string((const char*)gci.data() + 4, 2); }

std::string gci_file_name(const std::vector<uint8_t>& gci) {
    if (gci.size() < 64) return "";
    std::string name;
    for (size_t i = 8; i < 40 && gci[i]; i++) {
        const char ch = (char)gci[i];
        // Dolphin keeps the name as it is; anything a file name cannot hold is left out here.
        if ((unsigned char)ch < 0x20 || std::string("\\/:*?\"<>|").find(ch) != std::string::npos) continue;
        name.push_back(ch);
    }
    if (name.empty()) return "";
    return gci_maker(gci) + "-" + gci_game_code(gci) + "-" + name + ".gci";
}

std::vector<fs::path> game_gci_files(const fs::path& memcard, const std::string& disc_id) {
    std::vector<fs::path> out;
    if (disc_id.size() < 6) return out;
    std::error_code ec;
    for (auto it = fs::directory_iterator(memcard, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        if (!it->is_regular_file(e2)) continue;
        std::string ext = path_utf8(it->path().extension());
        for (char& ch : ext) ch = (char)std::tolower((unsigned char)ch);
        if (ext != ".gci") continue;
        std::vector<uint8_t> head;
        bool ok = false;
        head = platform::read_bytes(it->path(), &ok);
        if (!ok || gci_game_code(head) != disc_id.substr(0, 4) || gci_maker(head) != disc_id.substr(4, 2)) continue;
        out.push_back(it->path());
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool gci_whole(const std::vector<uint8_t>& gci) { return gci_blocks_ok(gci); }

std::vector<std::string> save_disc_ids(const InstalledGame& g) {
    if (g.disc_id.size() == 6) return {g.disc_id};
    std::vector<std::string> out;
    for (const AcceptedDisc& d : g.game.discs)
        if (d.disc_id.size() == 6 && std::find(out.begin(), out.end(), d.disc_id) == out.end()) out.push_back(d.disc_id);
    return out;
}

std::string gci_export_name(const std::vector<uint8_t>& gci, const std::string& fallback) {
    const std::string own = gci_file_name(gci);
    if (gci_whole(gci) && own.size() > 12) return own; // "01-GC6E-" and a name, ".gci"
    std::string out;
    for (char ch : fallback)
        out += ((unsigned char)ch < 0x20 || std::string("\\/:*?\"<>|").find(ch) != std::string::npos) ? '_' : ch;
    return (out.empty() ? std::string("memory card") : out) + ".gci";
}

GciInfo gci_info(const std::vector<uint8_t>& gci) {
    GciInfo out;
    if (gci.size() < 64) return out;
    auto be32 = [&](size_t at) {
        return (uint32_t)gci[at] << 24 | (uint32_t)gci[at + 1] << 16 | (uint32_t)gci[at + 2] << 8 | gci[at + 3];
    };
    out.whole = gci_whole(gci);
    out.blocks = (int)((gci[0x38] << 8) | gci[0x39]);
    // The comment: two 32-byte lines at its offset in the data (after the 64-byte header).
    const uint32_t at = be32(0x3C);
    if (out.whole && (uint64_t)at + 64 + 64 <= gci.size()) {
        for (int ln = 0; ln < 2; ln++) {
            std::string text;
            for (size_t i = 0; i < 32; i++) {
                const uint8_t c = gci[64 + at + ln * 32 + i];
                if (!c) break;
                if (c >= 0x20 && c < 0x7F) text += (char)c;
            }
            while (!text.empty() && text.back() == ' ') text.pop_back();
            if (text.empty()) continue;
            out.comment += (out.comment.empty() ? "" : " · ") + text;
        }
    }
    // Seconds since 2000-01-01 00:00 (the console's local time).
    const uint32_t secs = be32(0x28);
    if (secs) {
        int64_t days = secs / 86400, rest = secs % 86400;
        int year = 2000;
        for (;;) {
            const int len = (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0)) ? 366 : 365;
            if (days < len) break;
            days -= len;
            year++;
        }
        static const int month_days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        int month = 0;
        for (; month < 12; month++) {
            const int len = month_days[month] + (month == 1 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0) ? 1 : 0);
            if (days < len) break;
            days -= len;
        }
        char buf[32];
        std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d", year, month + 1, (int)days + 1, (int)(rest / 3600), (int)(rest / 60 % 60));
        out.modified = buf;
    }
    return out;
}

bool center_reminder(const CatalogGame& gc_game, bool gba_in_port, bool dont_show) {
    return gc_game.gamecube() && !gc_game.gba_port_games.empty() && gba_in_port && !dont_show;
}

bool gci_fits_disc(const std::vector<uint8_t>& gci, const std::string& disc_id) {
    return disc_id.size() == 6 && gci_whole(gci) && gci_game_code(gci) == disc_id.substr(0, 4) && gci_maker(gci) == disc_id.substr(4, 2);
}

GciAdoption adopt_gci(const fs::path& memcard, const std::string& disc_id, const fs::path& working, const std::vector<uint8_t>& before) {
    GciAdoption out;
    struct Changed {
        fs::path file;
        fs::file_time_type when;
        std::vector<uint8_t> data;
    };
    std::vector<Changed> changed;
    for (const fs::path& f : game_gci_files(memcard, disc_id)) {
        bool ok = false;
        std::vector<uint8_t> data = platform::read_bytes(f, &ok);
        if (!ok || data == before) continue;
        std::error_code ec;
        const fs::file_time_type when = fs::last_write_time(f, ec);
        changed.push_back({f, ec ? fs::file_time_type::min() : when, std::move(data)});
    }
    if (changed.empty()) return out;
    const fs::path in_place = working.lexically_normal();
    const auto newer = [&](const Changed& a, const Changed& b) {
        if (a.when != b.when) return a.when > b.when;
        const bool aw = a.file.lexically_normal() == in_place, bw = b.file.lexically_normal() == in_place;
        if (aw != bw) return aw;
        return a.file < b.file;
    };
    const Changed& pick = *std::min_element(changed.begin(), changed.end(), newer);
    out.from = pick.file;
    if (pick.file.lexically_normal() == in_place) {
        out.result = GciAdoption::Result::InPlace;
        return out;
    }
    std::string err;
    if (!platform::write_file_atomic(working, pick.data.data(), pick.data.size(), &err)) {
        out.result = GciAdoption::Result::Failed;
        out.error = "the memory card file " + path_utf8(pick.file.filename()) + " was not copied: " + err;
        return out;
    }
    bool ok = false;
    const std::vector<uint8_t> back = platform::read_bytes(working, &ok);
    if (!ok || back.size() != pick.data.size() ||
        platform::sha256_hex(back.data(), back.size()) != platform::sha256_hex(pick.data.data(), pick.data.size())) {
        out.result = GciAdoption::Result::Failed;
        out.error = "the copy of the memory card file " + path_utf8(pick.file.filename()) + " does not match it";
        return out;
    }
    out.result = GciAdoption::Result::Adopted;
    return out;
}

} // namespace pv::app::dolphin
