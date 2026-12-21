#include "EventBox.hpp"

#include <algorithm>

namespace pv::app::events {

namespace {
constexpr uint8_t kNameEnd = 0x50, kListEnd = 0xFF, kEgg = 0xFD;
constexpr uint8_t kPreamble = 0xFD, kNoData = 0xFE, kMailPreamble = 0x20;
constexpr uint8_t kGameDrives = 0x02, kAsksWhoDrives = 0x01;
constexpr uint8_t kTradeCenter = 0xD4;  // first generation: the menu's first line, with A pressed
constexpr uint8_t kTradeCenter2 = 0xD1; // second: the room behind the receptionist
constexpr uint8_t kChoice = 0x60, kRoomChoice = 0x70, kCancel = 0x0F, kNotAfterAll = 1, kTrade = 2;
constexpr uint8_t kNewVisit = 5;        // second: 75 before the parties cross, and again once the game has saved
constexpr size_t kList = 11 + 8;        // the trainer's name and the list of species
constexpr size_t kPatchListAt = 7;      // after zeros
constexpr size_t kMailText = 6 * (33 + 14); // the messages and who wrote them, before their patch list
constexpr size_t kMailTail = 8;         // the mail's last bytes are zeros: the block may end that much early

bool good_name(const uint8_t* p, size_t n) {
    const uint8_t* end = std::find(p, p + n, kNameEnd);
    // A name, ended, of characters that can be sent as they are.
    return end != p && end != p + n && std::none_of(p, end, [](uint8_t c) { return c < kNameEnd || c >= kPreamble; });
}

std::array<uint8_t, 11> name_of(const uint8_t* p) {
    std::array<uint8_t, 11> out;
    std::copy_n(p, 11, out.begin());
    std::fill(std::find(out.begin(), out.end(), kNameEnd), out.end(), kNameEnd); // no leftovers after its end
    return out;
}

void put16(std::vector<uint8_t>& v, size_t at, int x) {
    v[at] = (uint8_t)(x >> 8);
    v[at + 1] = (uint8_t)x;
}

// The second generation's stats, from the level, the DVs and the stat experience.
void fill_stats(std::vector<uint8_t>& d, const BaseStats& base, bool egg) {
    const int level = d[31], atk = d[21] >> 4, def = d[21] & 15, spd = d[22] >> 4, spc = d[22] & 15;
    const int hp = (atk & 1) << 3 | (def & 1) << 2 | (spd & 1) << 1 | (spc & 1);
    const int dv[6] = {hp, atk, def, spd, spc, spc};
    for (int i = 0; i < 6; i++) {
        const size_t e = 11 + 2 * (size_t)std::min(i, 4); // both Specials share one stat experience
        const int exp = d[e] << 8 | d[e + 1];
        int root = 0;
        while (root < 255 && root * root < exp) root++;
        const int x = ((base[(size_t)i] + dv[i]) * 2 + root / 4) * level / 100;
        put16(d, 36 + 2 * (size_t)i, i == 0 ? x + level + 10 : x + 5);
    }
    const int max_hp = d[36] << 8 | d[37];
    put16(d, 34, egg ? 0 : max_hp); // an egg has no HP until it hatches
}
} // namespace

bool parse_gift(const std::vector<uint8_t>& f, const BaseStats& base, Gift* out, std::string* err) {
    auto no = [&](const char* why) {
        if (err) *err = why;
        return false;
    };
    const bool gen2 = f.size() == 73;
    if (f.size() != 69 && !gen2) return no("not one Pokémon of the international Game Boy games (69 or 73 bytes)");
    if (f[0] != 1 || f[2] != kListEnd) return no("not a list of one Pokémon");
    const bool egg = gen2 && f[1] == kEgg;
    if (f[1] == 0 || f[1] == kListEnd || f[3] == 0 || f[3] >= kEgg || (f[1] != f[3] && !egg)) return no("the species does not match");
    Gift g;
    g.generation = gen2 ? 2 : 1;
    g.species = f[1];
    const size_t n = gen2 ? 48 : 44;
    g.data.assign(f.begin() + 3, f.begin() + 3 + (std::ptrdiff_t)n);
    const uint8_t *trainer = f.data() + 3 + n, *nickname = trainer + 11;
    if (!good_name(trainer, 11) || !good_name(nickname, 11)) return no("a name the games cannot send");
    g.trainer = name_of(trainer);
    g.nickname = name_of(nickname);
    const int level = g.data[gen2 ? 31 : 33];
    if (level < 1 || level > 100) return no("no level");
    if (gen2 && !(g.data[36] | g.data[37])) {
        if (std::any_of(base.begin(), base.end(), [](int b) { return b < 1 || b > 255; })) return no("no stats");
        fill_stats(g.data, base, egg);
    }
    if (!egg && !(g.data[34] | g.data[35])) return no("no HP");
    *out = std::move(g);
    return true;
}

EventBox::EventBox(const Gift& gift) : m_gen2(gift.generation == 2) {
    // The numbers only have to be there: the game that drives the clock uses its own.
    for (size_t i = 0; i < kRandom; i++) m_random.push_back((uint8_t)(0x11 * (i + 1)));
    m_party.assign(m_gen2 ? kParty2 : kParty, 0);
    m_patch.assign(m_gen2 ? kPatch2 : kPatch, 0);
    const size_t patched_at = kList, mon_at = kList + (m_gen2 ? 2 : 0); // the trainer's number is in the patched part
    const size_t trainers_at = mon_at + 6 * gift.data.size(), nicknames_at = trainers_at + 6 * 11;
    std::copy(gift.trainer.begin(), gift.trainer.end(), m_party.begin());
    m_party[11] = 1;
    m_party[12] = gift.species;
    std::fill_n(m_party.begin() + 13, 6, kListEnd);
    if (m_gen2) std::copy_n(gift.data.begin() + 6, 2, m_party.begin() + (std::ptrdiff_t)patched_at); // its trainer's
    for (size_t i = 0; i < 6; i++) m_party[trainers_at + i * 11] = m_party[nicknames_at + i * 11] = kNameEnd;
    std::copy(gift.data.begin(), gift.data.end(), m_party.begin() + (std::ptrdiff_t)mon_at);
    std::copy(gift.trainer.begin(), gift.trainer.end(), m_party.begin() + (std::ptrdiff_t)trainers_at);
    std::copy(gift.nickname.begin(), gift.nickname.end(), m_party.begin() + (std::ptrdiff_t)nicknames_at);
    // FE means "no data" on the cable: it goes as FF, and its place (from 1) in a list. The list has
    // two parts, each ended by FF; the one Pokémon of this party is always within the first.
    size_t at = kPatchListAt;
    for (size_t i = patched_at; i < mon_at + gift.data.size(); i++)
        if (m_party[i] == kNoData) {
            m_party[i] = 0xFF;
            m_patch[at++] = (uint8_t)(i - patched_at + 1);
        }
    m_patch[at++] = kListEnd;
    m_patch[at] = kListEnd;
    if (m_gen2) { // no mail: empty messages, and an empty patch list
        m_mail.assign(kMail2, 0);
        m_mail[kMailText] = kListEnd;
    }
}

void EventBox::restart() {
    m_step = Step::Link;
    m_at = 0;
    m_preamble = false;
    m_choice = -1;
    m_after = 0;
}

void EventBox::cut() {
    restart();
    m_last = -1;
    if (!m_given) m_stage = BoxStage::Waiting;
}

const std::vector<uint8_t>& EventBox::block_data() const {
    return m_step == Step::Random ? m_random : m_step == Step::Party ? m_party : m_step == Step::Patch ? m_patch : m_mail;
}

// The blocks. The box's byte goes back in the same exchange as the game's of the same place.
uint8_t EventBox::block(uint8_t in) {
    const uint8_t preamble = m_step == Step::Mail ? kMailPreamble : kPreamble;
    if (!m_preamble) {
        m_preamble = in == preamble;
        return m_preamble ? preamble : 0x00;
    }
    if (m_at == 0 && (in == preamble || in == kNoData)) return preamble;
    const std::vector<uint8_t>& from = block_data();
    const uint8_t out = from[m_at++];
    if (m_at == from.size() - (m_step == Step::Mail ? kMailTail : 0)) {
        m_at = 0;
        m_preamble = false;
        m_step = m_step == Step::Random  ? Step::Party
                 : m_step == Step::Party ? Step::Patch
                 : m_step == Step::Patch && m_gen2 ? Step::Mail
                                                   : Step::Select;
        if (m_step == Step::Select && !m_given) m_stage = BoxStage::Choosing;
    }
    return out;
}

void EventBox::give() {
    m_given = true;
    m_stage = BoxStage::Done;
    m_step = Step::Link;
}

// The game stopped repeating its choice: both have the other's.
void EventBox::chosen(uint8_t n) {
    switch (m_step) {
    case Step::Select:
        // Cancelled: back to the room, where the console can be used again.
        m_step = n == kCancel ? Step::Link : Step::Confirm;
        if (m_step == Step::Link && !m_given) m_stage = BoxStage::Connected;
        break;
    case Step::Confirm:
        m_step = n == kTrade && !m_given ? Step::Traded : Step::Select;
        m_after = 0;
        if (m_step == Step::Traded) m_stage = BoxStage::Trading;
        break;
    case Step::Traded:
        if (m_gen2) m_step = Step::Saving;
        else if (++m_after == 2) give(); // the game has saved
        break;
    default: break;
    }
}

uint8_t EventBox::exchange(uint8_t in, double now) {
    // Silence within a block, or the first byte of a new link anywhere else: the game was reset.
    if ((in_block() && m_last >= 0 && now - m_last > kGone) || (!in_block() && in == kAsksWhoDrives)) {
        restart();
        if (!m_given) m_stage = BoxStage::Connected;
    }
    m_last = now;
    m_bytes++;
    if (in_block()) return block(in);

    const uint8_t kind = in & 0xF0;
    if (kind == kChoice || (m_gen2 && kind == kRoomChoice)) {
        m_choice = in & 0x0F;
        switch (m_step) {
        // The first of its party, the only one it has; Cancel along with the player, as the game
        // leaves only when both choose it (and goes on to the question when only the other does).
        case Step::Select: return m_choice == kCancel ? in : kind;
        // One gift: after it, the answer is no ("the trade was canceled").
        case Step::Confirm: return kind | (m_given ? kNotAfterAll : kTrade);
        case Step::Traded: return in;
        case Step::Saving:
            if (m_choice == kNewVisit) give(); // the game has saved, and goes on to the next trade
            return in;
        // The second generation counts on the other one's answer: the receptionist's 61 (0 would be
        // a first-generation game), 75 and 76 before the parties cross.
        default: return m_gen2 ? in : kChoice;
        }
    }
    if (in == 0x00 && m_choice >= 0) {
        const uint8_t n = (uint8_t)m_choice;
        m_choice = -1;
        chosen(n);
        return 0x00;
    }
    if (in == kAsksWhoDrives) return kGameDrives;
    if (kind == 0xD0) return m_gen2 ? kTradeCenter2 : kTradeCenter; // always the Trade Center: the box cannot battle
    if (in == kPreamble && m_step == Step::Link) {
        m_step = Step::Random;
        m_at = 0;
        m_preamble = true;
        if (!m_given) m_stage = BoxStage::Block;
        return kPreamble;
    }
    return 0x00;
}

} // namespace pv::app::events
