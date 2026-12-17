#include "TransferPak.hpp"

#include <algorithm>
#include <map>

#include "../platform/Fs.hpp"
#include "../platform/PadBits.hpp"

namespace pv::app::pak {

namespace {

// A Game Boy save (a Transfer Pak's) or a Game Boy Advance one (a GameCube game's port 2).
bool game_boy_save(SaveFormat f) {
    return f == SaveFormat::Gen1 || f == SaveFormat::GoldSilver || f == SaveFormat::Crystal || is_gen3_format(f);
}

// Ready only when the save is whole and of its own game's generation.
CartState state_of(const SaveLibrary& library, const std::string& save_id, SaveFormat format) {
    if (library.is_locked(save_id)) return CartState::InUse;
    const SaveSummary s = library.summarize(save_id);
    if (!s.has_data) return CartState::NoData;
    // Gold and Silver share a layout, Crystal has its own: the bytes must be of the game's.
    bool read = false;
    const std::vector<uint8_t> data = platform::read_bytes(library.canonical_path(save_id), &read);
    const bool whole = s.valid && read && detect_format(data) == format;
    return whole ? CartState::Ready : CartState::Damaged;
}

} // namespace

const std::vector<std::string>& gen1_games() {
    static const std::vector<std::string> games{"pokered", "pokeblue", "pokeyellow"};
    return games;
}

bool takes_gen2(const std::vector<std::string>& takes) {
    return std::any_of(takes.begin(), takes.end(), [](const std::string& g) {
        return format_for_game(g) == SaveFormat::GoldSilver || format_for_game(g) == SaveFormat::Crystal;
    });
}

bool takes_game(const std::vector<std::string>& takes, const std::string& game) {
    return std::find(takes.begin(), takes.end(), game) != takes.end();
}

PickerShape picker_shape(const std::vector<std::string>& takes) {
    const bool gba = std::any_of(takes.begin(), takes.end(), [](const std::string& g) { return is_gen3_format(format_for_game(g)); });
    if (gba) return PickerShape{kPorts, NothingText::GameBoyAdvance};
    return PickerShape{kPorts, takes_gen2(takes) ? NothingText::AnyGameBoy : NothingText::Gen1};
}

std::vector<Cart> offered(const SaveLibrary& library, const std::vector<InstalledGame>& games,
                          const std::vector<std::string>& takes) {
    std::vector<Cart> carts, others;
    std::map<std::string, std::string> created;
    for (int i = 0; i < (int)games.size(); i++) {
        const std::string& game = games[(size_t)i].game.id;
        // Only cartridges the Transfer Pak takes whose ROM Stadium can be given: a known dump in the
        // ROMs folder.
        const InstalledGame& g = games[(size_t)i];
        const bool rom = !g.source.file.empty() && g.source.sha1.size() == 40;
        const SaveFormat format = format_for_game(game);
        if (!game_boy_save(format) || !takes_game(takes, game) || !rom) continue;
        const std::string here = library.cartridge_save(game);
        for (const SaveRecord& r : library.saves_for_game(game)) {
            Cart c{r.id, game, i, r.id == here, state_of(library, r.id, format)};
            created[r.id] = r.created; // empty for the oldest ones, so they sort first
            (c.in_cartridge ? carts : others).push_back(std::move(c));
        }
    }
    std::stable_sort(others.begin(), others.end(),
                     [&](const Cart& a, const Cart& b) { return created[a.save_id] < created[b.save_id]; });
    carts.insert(carts.end(), others.begin(), others.end());
    return carts;
}

Picker::Picker(std::vector<Cart> carts, int ports) : m_carts(std::move(carts)), m_port_count(std::clamp(ports, 1, kPorts)) {
    for (int i = 0; i < (int)m_carts.size() && m_cart < 0; i++)
        if (m_carts[(size_t)i].state == CartState::Ready) m_cart = i;
    if (m_cart < 0) {
        m_row = Row::Buttons;
        if (!m_carts.empty()) m_cart = 0;
    }
}

const Cart* Picker::cart(const std::string& save_id) const {
    for (const Cart& c : m_carts)
        if (c.save_id == save_id) return &c;
    return nullptr;
}

int Picker::port_of(const std::string& save_id) const {
    if (save_id.empty()) return -1;
    const auto it = std::find(m_ports.begin(), m_ports.end(), save_id);
    return it == m_ports.end() ? -1 : (int)(it - m_ports.begin());
}

bool Picker::any_picked() const {
    return std::any_of(m_ports.begin(), m_ports.end(), [](const std::string& s) { return !s.empty(); });
}

bool Picker::any_ready() const {
    return std::any_of(m_carts.begin(), m_carts.end(), [](const Cart& c) { return c.state == CartState::Ready; });
}

Pick Picker::toggle(int index) {
    if (index < 0 || index >= (int)m_carts.size()) return Pick::Unusable;
    const Cart& c = m_carts[(size_t)index];
    if (const int port = port_of(c.save_id); port >= 0) {
        empty_port(port);
        return Pick::Unpicked;
    }
    if (c.state != CartState::Ready) return Pick::Unusable;
    const auto end = m_ports.begin() + m_port_count;
    const auto free = std::find(m_ports.begin(), end, std::string());
    if (free == end) return Pick::Full;
    *free = c.save_id;
    return Pick::Picked;
}

void Picker::empty_port(int port) {
    m_ports[(size_t)port].clear();
    if (!any_picked()) m_button = kNoThanks; // Start cannot be pressed any more
}

std::vector<std::string> Picker::refresh(std::vector<Cart> carts) {
    const std::string focused = m_cart >= 0 ? m_carts[(size_t)m_cart].save_id : std::string();
    m_carts = std::move(carts);
    std::vector<std::string> out;
    for (int port = 0; port < kPorts; port++) {
        const std::string id = m_ports[(size_t)port];
        if (id.empty()) continue;
        const Cart* c = cart(id);
        if (c && c->state == CartState::Ready) continue;
        out.push_back(id);
        empty_port(port);
    }
    m_cart = m_carts.empty() ? -1 : std::clamp(m_cart, 0, (int)m_carts.size() - 1);
    for (int i = 0; i < (int)m_carts.size(); i++)
        if (m_carts[(size_t)i].save_id == focused) m_cart = i;
    if (m_cart < 0) m_row = Row::Buttons;
    return out;
}

void Picker::focus_cart(int index) {
    if (index < 0 || index >= (int)m_carts.size()) return;
    m_cart = index;
    m_row = Row::Carts;
}

void Picker::focus_button(int button) {
    m_button = button == kStart && any_picked() ? kStart : kNoThanks;
    m_row = Row::Buttons;
}

bool Picker::move(int dx, int dy) {
    if (dy > 0 && m_row == Row::Carts) {
        focus_button(kStart); // where the player goes next, if something is picked
        return true;
    }
    if (dy < 0 && m_row == Row::Buttons && m_cart >= 0) {
        m_row = Row::Carts;
        return true;
    }
    if (dx == 0) return false;
    if (m_row == Row::Buttons) {
        const int before = m_button;
        focus_button(dx > 0 ? kStart : kNoThanks);
        return m_button != before;
    }
    const int next = m_cart + (dx > 0 ? 1 : -1);
    if (next < 0 || next >= (int)m_carts.size()) return false;
    m_cart = next;
    return true;
}

std::vector<PakCart> Picker::session_carts(const std::vector<InstalledGame>& games) const {
    std::vector<PakCart> out;
    for (int port = 0; port < kPorts; port++)
        if (const Cart* c = cart(m_ports[(size_t)port]))
            for (const InstalledGame& g : games)
                if (g.game.id == c->game_id) {
                    out.push_back(PakCart{port + 1, c->save_id, c->game_id, g.source});
                    break;
                }
    return out;
}

bool carts_still_there(const std::vector<InstalledGame>& games, std::vector<PakCart>* carts) {
    std::vector<PakCart> now = *carts;
    for (PakCart& c : now) {
        const auto it = std::find_if(games.begin(), games.end(), [&](const InstalledGame& g) { return g.game.id == c.game_id; });
        if (it == games.end()) return false;
        c.source = it->source;
    }
    *carts = std::move(now);
    return true;
}

bool carts_for(const std::vector<std::string>& ports, const SaveLibrary& library, const std::vector<InstalledGame>& games,
               std::vector<PakCart>* out, std::string* why, const std::vector<std::string>& takes) {
    out->clear();
    for (size_t i = (size_t)kPorts; i < ports.size(); i++)
        if (!ports[i].empty() && ports[i] != "-") {
            *why = "the game runtime has one Transfer Pak, in port 1; '" + ports[i] + "' is for port " + std::to_string(i + 1);
            return false;
        }
    if (ports.size() > 4) { // empty ones beyond the console's four ports
        *why = "a Nintendo 64 has four ports, and the game runtime one Transfer Pak, in port 1: give one save";
        return false;
    }
    const std::vector<Cart> carts = offered(library, games, takes);
    const bool gen2 = takes_gen2(takes);
    for (size_t i = 0; i < ports.size(); i++) {
        const std::string& id = ports[i];
        if (id.empty() || id == "-") continue;
        const auto it = std::find_if(carts.begin(), carts.end(), [&](const Cart& c) { return c.save_id == id; });
        const bool twice = std::any_of(out->begin(), out->end(), [&](const PakCart& p) { return p.save_id == id; });
        if (it == carts.end() || it->state != CartState::Ready || twice) {
            const std::string none = gen2 ? "is no save of a game this Transfer Pak takes" : "is no Red, Blue or Yellow save here";
            *why = "save '" + id + "' " + (twice ? "is given twice" : it == carts.end() ? none : "cannot be used now");
            return false;
        }
        out->push_back(PakCart{(int)i + 1, id, it->game_id, games[(size_t)it->game].source});
    }
    return true;
}

} // namespace pv::app::pak
