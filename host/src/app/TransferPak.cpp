#include "TransferPak.hpp"

#include <algorithm>
#include <map>

#include "../platform/Fs.hpp"
#include "../platform/PadBits.hpp"

namespace pv::app::pak {

namespace {

CartState state_of(const SaveLibrary& library, const std::string& save_id) {
    if (library.is_locked(save_id)) return CartState::InUse;
    const SaveSummary s = library.summarize(save_id);
    if (!s.has_data) return CartState::NoData;
    return s.gen1 ? CartState::Ready : CartState::Damaged;
}

} // namespace

std::vector<Cart> offered(const SaveLibrary& library, const std::vector<InstalledGame>& games, bool runtime) {
    std::vector<Cart> carts, others;
    std::map<std::string, std::string> created;
    for (int i = 0; i < (int)games.size(); i++) {
        const std::string& game = games[(size_t)i].game.id;
        // Only Gen 1 cartridges whose ROM Stadium can be given: a known dump in the ROMs folder for the
        // game runtime, a build's own copy for a build of Stadium.
        const InstalledGame& g = games[(size_t)i];
        const bool rom = runtime ? !g.source.file.empty() && g.source.sha1.size() == 40 : !g.rom.empty();
        if (format_for_game(game) != SaveFormat::Gen1 || !rom) continue;
        const std::string here = library.cartridge_save(game);
        for (const SaveRecord& r : library.saves_for_game(game)) {
            Cart c{r.id, game, i, r.id == here, state_of(library, r.id)};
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
            out.push_back(PakCart{port + 1, c->save_id, c->game_id, games[(size_t)c->game].rom, games[(size_t)c->game].source});
    return out;
}

bool carts_for(const std::vector<std::string>& ports, const SaveLibrary& library, const std::vector<InstalledGame>& games,
               std::vector<PakCart>* out, std::string* why, bool runtime) {
    out->clear();
    if (ports.size() > (size_t)kPorts) {
        *why = "there are only four ports";
        return false;
    }
    const int usable = runtime ? kRuntimePorts : kPorts;
    for (size_t i = (size_t)usable; i < ports.size(); i++)
        if (!ports[i].empty() && ports[i] != "-") {
            *why = usable == 1 ? "the game runtime has a Transfer Pak in port 1 only, and '" + ports[i] + "' is for port " +
                                     std::to_string(i + 1)
                               : "there are only " + std::to_string(usable) + " ports";
            return false;
        }
    const std::vector<Cart> carts = offered(library, games, runtime);
    for (size_t i = 0; i < ports.size(); i++) {
        const std::string& id = ports[i];
        if (id.empty() || id == "-") continue;
        const auto it = std::find_if(carts.begin(), carts.end(), [&](const Cart& c) { return c.save_id == id; });
        const bool twice = std::any_of(out->begin(), out->end(), [&](const PakCart& p) { return p.save_id == id; });
        if (it == carts.end() || it->state != CartState::Ready || twice) {
            *why = "save '" + id + "' " + (twice ? "is given twice" : it == carts.end() ? "is no Red, Blue or Yellow save here" : "cannot be used now");
            return false;
        }
        out->push_back(PakCart{(int)i + 1, id, it->game_id, games[(size_t)it->game].rom, games[(size_t)it->game].source});
    }
    return true;
}

platform::GameVariables load(const std::vector<PakCart>& carts, const fs::path& session_dir, std::vector<SaveUse>* uses) {
    platform::GameVariables out;
    for (const PakCart& c : carts) {
        // Named after its game: that is how a copy that was set aside finds it again.
        const fs::path copy = session_dir / ("port" + std::to_string(c.port)) / platform::path_from_utf8(c.game_id + ".sav");
        uses->push_back(SaveUse{c.save_id, copy, c.port});
        const std::wstring name = L"PSR_TRANSFER_PAK_P" + std::to_wstring(c.port);
        out.push_back({name + L"_ROM", fs::absolute(c.rom).wstring()});
        out.push_back({name + L"_SAVE", fs::absolute(copy).wstring()});
    }
    return out;
}

} // namespace pv::app::pak
