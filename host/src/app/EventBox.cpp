#include "EventBox.hpp"

#include <algorithm>

namespace pv::app::events {

namespace {
constexpr uint8_t kNameEnd = 0x50, kListEnd = 0xFF;
constexpr uint8_t kPreamble = 0xFD, kNoData = 0xFE;
constexpr uint8_t kGameDrives = 0x02, kAsksWhoDrives = 0x01;
constexpr uint8_t kTradeCenter = 0xD4; // the menu's first line, with A pressed
constexpr uint8_t kChoice = 0x60, kCancel = 0x0F, kNotAfterAll = 1, kTrade = 2;
constexpr size_t kPartyAt = 11 + 8; // after the trainer's name and the list of species
constexpr size_t kTrainersAt = kPartyAt + 6 * 44, kNicknamesAt = kTrainersAt + 6 * 11;
constexpr size_t kPatchListAt = 7; // after zeros

bool good_name(const uint8_t* p, size_t n) {
    const uint8_t* end = std::find(p, p + n, kNameEnd);
    // A name, ended, of characters that can be sent as they are.
    return end != p && end != p + n && std::none_of(p, end, [](uint8_t c) { return c < kNameEnd || c >= kPreamble; });
}
} // namespace

bool parse_pk1(const std::vector<uint8_t>& f, Gen1Gift* out, std::string* err) {
    auto no = [&](const char* why) {
        if (err) *err = why;
        return false;
    };
    if (f.size() != 69) return no("not one Pokémon of the international Game Boy games (69 bytes)");
    if (f[0] != 1 || f[2] != kListEnd) return no("not a list of one Pokémon");
    if (f[1] == 0 || f[1] == kListEnd || f[1] != f[3]) return no("the species does not match");
    Gen1Gift g;
    g.species = f[1];
    std::copy_n(f.begin() + 3, 44, g.data.begin());
    std::copy_n(f.begin() + 47, 11, g.trainer.begin());
    std::copy_n(f.begin() + 58, 11, g.nickname.begin());
    if (!good_name(g.trainer.data(), 11) || !good_name(g.nickname.data(), 11)) return no("a name the games cannot send");
    const int level = g.data[33], hp = g.data[34] << 8 | g.data[35];
    if (level < 1 || level > 100 || hp == 0) return no("no level or no HP");
    *out = g;
    return true;
}

EventBox::EventBox(const Gen1Gift& gift) {
    // The numbers only have to be there: the game that drives the clock uses its own.
    for (size_t i = 0; i < kRandom; i++) m_random[i] = (uint8_t)(0x11 * (i + 1));
    std::copy(gift.trainer.begin(), gift.trainer.end(), m_party.begin());
    m_party[11] = 1;
    m_party[12] = gift.species;
    std::fill_n(m_party.begin() + 13, 6, kListEnd);
    for (size_t i = 0; i < 6; i++) m_party[kTrainersAt + i * 11] = m_party[kNicknamesAt + i * 11] = kNameEnd;
    std::copy(gift.data.begin(), gift.data.end(), m_party.begin() + kPartyAt);
    std::copy(gift.trainer.begin(), gift.trainer.end(), m_party.begin() + kTrainersAt);
    std::copy(gift.nickname.begin(), gift.nickname.end(), m_party.begin() + kNicknamesAt);
    // FE means "no data" on the cable: it goes as FF, and its place (from 1) in a list. The list has
    // two parts, each ended by FF; the one Pokémon of this party is always within the first.
    size_t at = kPatchListAt;
    for (size_t i = 0; i < gift.data.size(); i++)
        if (m_party[kPartyAt + i] == kNoData) {
            m_party[kPartyAt + i] = 0xFF;
            m_patch[at++] = (uint8_t)(i + 1);
        }
    m_patch[at++] = kListEnd;
    m_patch[at] = kListEnd;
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

// The three blocks. The box's byte goes back in the same exchange as the game's of the same place.
uint8_t EventBox::block(uint8_t in) {
    if (!m_preamble) {
        m_preamble = in == kPreamble;
        return m_preamble ? kPreamble : 0x00;
    }
    if (m_at == 0 && (in == kPreamble || in == kNoData)) return kPreamble;
    const uint8_t* from = m_step == Step::Random ? m_random.data() : m_step == Step::Party ? m_party.data() : m_patch.data();
    const size_t size = m_step == Step::Random ? kRandom : m_step == Step::Party ? kParty : kPatch;
    const uint8_t out = from[m_at++];
    if (m_at == size) {
        m_at = 0;
        m_preamble = false;
        m_step = m_step == Step::Random ? Step::Party : m_step == Step::Party ? Step::Patch : Step::Select;
        if (m_step == Step::Select && !m_given) m_stage = BoxStage::Choosing;
    }
    return out;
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
        if (++m_after == 2) { // the game has saved
            m_given = true;
            m_stage = BoxStage::Done;
            m_step = Step::Link;
        }
        break;
    default: break;
    }
}

uint8_t EventBox::exchange(uint8_t in, double now) {
    const bool in_block = m_step == Step::Random || m_step == Step::Party || m_step == Step::Patch;
    // Silence within a block, or the first byte of a new link anywhere else: the game was reset.
    if ((in_block && m_last >= 0 && now - m_last > kGone) || (!in_block && in == kAsksWhoDrives)) {
        restart();
        if (!m_given) m_stage = BoxStage::Connected;
    }
    m_last = now;
    m_bytes++;
    if (m_step == Step::Random || m_step == Step::Party || m_step == Step::Patch) return block(in);

    if ((in & 0xF0) == kChoice) {
        m_choice = in & 0x0F;
        switch (m_step) {
        // The first of its party, the only one it has; Cancel along with the player, as the game
        // leaves only when both choose it (and goes on to the question when only the other does).
        case Step::Select: return m_choice == kCancel ? in : kChoice;
        // One gift: after it, the answer is no ("the trade was canceled").
        case Step::Confirm: return kChoice | (m_given ? kNotAfterAll : kTrade);
        case Step::Traded: return in;
        default: return kChoice;
        }
    }
    if (in == 0x00 && m_choice >= 0) {
        const uint8_t n = (uint8_t)m_choice;
        m_choice = -1;
        chosen(n);
        return 0x00;
    }
    if (in == kAsksWhoDrives) return kGameDrives;
    if ((in & 0xF0) == 0xD0) return kTradeCenter; // always the Trade Center: the box cannot battle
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
