// The event gifts on offer (games.json "eventGifts"): Pokémon that were given out at Nintendo's events,
// each a small file in the Project Pokémon events archive. Poke Vault ships only this list. The file
// the player picks is downloaded from the archive, at the version pinned in the list, and used only
// when it is byte for byte the one the list was made with (its size and SHA-256).
//
// A gift can also come from one of Nintendo's event cartridges: the player's own dump in the ROMs
// folder, known by its SHA-1 and run as it is. It sends its gift to the game's own Mystery Gift.
//
// A Generation 5 DS game gets its gift by its own Mystery Gift over Wi-Fi, from the local gift service
// (app/DsGiftServer): the archive's file is what Nintendo's service sent, sent again as it is.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace pv::app::events {

struct EventGift {
    std::string id;       // in library.json, once given: never changes
    int species = 0;      // National Pokédex number (its picture)
    std::string name;     // "Mew"
    std::string trainer;  // the trainer's name it carries
    std::string event;    // where it was given out
    std::vector<std::string> games; // the games it can be traded to
    // The RetroAchievements achievements a save can no longer earn, for good, when it gets the gift
    // before owning that species, by game: their titles, or none for almost the whole set.
    struct Lock {
        std::string game;
        std::vector<std::string> achievements;
    };
    std::vector<Lock> locks;
    std::array<int, 6> base{};      // its species' base stats, for a file that leaves the stats out (all zero: none)
    std::string url;      // https, percent-encoded
    std::string sha256;   // lower case
    uint64_t size = 0;
    int card = 0;         // a DS gift: its Wonder Card's number, which the save keeps once it has it
    bool wifi() const { return card > 0; }
    std::string cart;     // the SHA-1 of the event cartridge that gives it (lower case); empty: a file (url, sha256, size)
};

// Entries that miss anything, repeat an id or are not on https are left out.
std::vector<EventGift> parse_event_gifts(const std::string& games_json);
// A path as it goes into a URL: UTF-8, everything but letters, digits and -._~/ percent-encoded.
std::string url_path(const std::string& path);
// Those for one game, in the list's order.
std::vector<EventGift> gifts_for(const std::vector<EventGift>& all, const std::string& game_id);
// What the gift locks in that game, or null.
const EventGift::Lock* lock_for(const EventGift& gift, const std::string& game_id);
// Whether the bytes are the gift's file.
bool gift_file_ok(const EventGift& gift, const std::vector<uint8_t>& bytes);

} // namespace pv::app::events
