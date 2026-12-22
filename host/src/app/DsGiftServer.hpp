// What a Generation 4 or 5 DS game talks to when it asks for a Mystery Gift over Nintendo WFC, as far as one
// gift needs it: a name server that knows only this PC, the sign-in and the download service, the friend
// service's profile and its status answer. The game's own way of getting a gift, answered on this PC alone:
// no game file and no save is changed here, and nothing asks the internet. Only the protocols, as bytes in
// and bytes out; the sockets are in platform/DsGiftHost. No Windows or Siv3D code.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace pv::app::wfc {

using Bytes = std::vector<uint8_t>;

// Where the emulated DS finds this PC (melonDS DS's own network: 10.64.0.1 is the PC's 127.0.0.1).
constexpr std::array<uint8_t, 4> kHostAddress{10, 64, 0, 1};
constexpr const char* kServerName = "nas.nintendowifi.net";

std::array<uint8_t, 16> md5(const void* data, size_t size);
std::string md5_hex(const std::string& s);

class Rc4 {
public:
    Rc4() = default;
    explicit Rc4(const Bytes& key);
    void apply(uint8_t* data, size_t size);

private:
    std::array<uint8_t, 256> m_s{};
    uint8_t m_i = 0, m_j = 0;
};

// The answer to a name query: every name is this PC. Empty for anything that is not one plain question.
Bytes dns_reply(const uint8_t* query, size_t size);
// The answer to the friend service's "is it up" question; empty for any other packet.
Bytes status_reply(const uint8_t* query, size_t size);

// The DS's Wi-Fi settings, as melonDS DS reads them (wfcsettings.bin): one connection, to the emulated
// access point, with the name server at kHostAddress.
Bytes wifi_settings();

// The server's side of the secure connection a DS makes: SSL 3.0, RSA, RC4 with SHA-1 or MD5.
class Ssl3 {
public:
    struct Keys {
        std::vector<Bytes> chain; // DER: the server's certificate, then Nintendo's that signed it
        // The RSA answer to the game's secret (PKCS #1 v1.5 removed); false when it does not decrypt.
        std::function<bool(const Bytes& secret, Bytes* plain)> decrypt;
        std::function<void(uint8_t* out, size_t size)> random;
    };
    explicit Ssl3(Keys keys) : m_keys(std::move(keys)) {}

    void feed(const uint8_t* data, size_t size); // what came in
    void send(const std::string& plain);         // once open
    void close();
    Bytes take_out();          // to send now
    std::string take_plain();  // what the game said
    bool open() const { return m_step == Step::Open; }
    bool ended() const { return m_step == Step::Closed || m_step == Step::Failed; }
    const std::string& error() const { return m_error; }

private:
    enum class Step { Hello, Key, Cipher, Finished, Open, Closed, Failed };
    void fail(const std::string& why);
    void record(uint8_t type, Bytes body);
    void message(const Bytes& m);
    void hello(const Bytes& m);
    void key_exchange(const Bytes& m);
    void say(uint8_t type, const Bytes& body);
    void out(uint8_t type, const uint8_t* data, size_t size);
    Bytes mac(const Bytes& secret, uint64_t seq, uint8_t type, const uint8_t* data, size_t size) const;
    Bytes finished(const char* who) const;
    Bytes hash(const Bytes& b) const;

    Keys m_keys;
    Step m_step = Step::Hello;
    std::string m_error;
    Bytes m_in, m_out, m_said, m_messages; // unread bytes, bytes to send, the handshake so far, unread handshake
    std::string m_plain;
    Bytes m_client_random, m_server_random, m_master, m_mac_in, m_mac_out;
    bool m_sha = true, m_locked_in = false, m_locked_out = false;
    uint64_t m_seq_in = 0, m_seq_out = 0;
    Rc4 m_rc_in, m_rc_out;
};

// One gift on offer: the file as the event gave it.
struct Offer {
    std::string name; // the file's name in the list
    Bytes file;
};
// A Generation 5 gift file: its size, its check sum, a card.
constexpr size_t kGen5GiftSize = 720;
bool gen5_gift_ok(const Bytes& file);
uint32_t gen5_gift_games(const Bytes& file); // the games it is for, a bit each
int gen5_gift_card(const Bytes& file);       // the card's number
// A Generation 4 card as archives keep it (the gift, then the card's page) becomes the file the service
// sent: the page's first 80 bytes ahead of it all, a Pokémon in it scrambled as the games store one.
constexpr size_t kGen4CardSize = 856, kGen4GiftSize = 936;
Bytes gen4_gift(const Bytes& card); // empty: not a card
// What to serve for a gift's archive file of either generation, empty when it is neither; its card's number.
Bytes served_gift(const Bytes& file);
int served_card(const Bytes& served);

struct Request {
    std::string method, path, host;
    std::map<std::string, std::string> fields; // the form, decoded
};
// Takes one whole request off the front of `buffer`: 1 taken, 0 more bytes needed, -1 not a request.
int take_request(std::string& buffer, Request* out);
// The answer, whole (headers and body). `now`: "YYYYMMDDhhmmss"; `token`: 60 random hex digits.
std::string answer(const Request& r, const Offer& offer, const std::string& now, const std::string& token);
// Whether this request fetched the gift itself.
bool fetches_gift(const Request& r, const Offer& offer);

// One connection to the friend service: just enough of a profile for the game to go on.
class Profile {
public:
    std::string hello() const;
    std::string feed(const std::string& data); // the answers to send
    bool ended() const { return m_ended; }

private:
    std::string m_buffer;
    std::map<std::string, std::string> m_names;
    bool m_ended = false;
};

// Certificates, DER. The player's own dump of a Wii's client certificate signs the server's certificate
// once; a DS trusts what it signed.
struct RsaKey {
    Bytes n, e, d, p, q; // big endian, without leading zeros
};
// A private key as a file: PEM ("RSA PRIVATE KEY" or "PRIVATE KEY") or DER. False for anything else, an
// encrypted key included.
bool parse_private_key(const Bytes& file, RsaKey* out);
bool key_is_encrypted(const Bytes& file);
struct Certificate {
    Bytes der, subject; // whole; its subject's name as it stands in it
    std::string common_name;
    Bytes n, e;
};
bool parse_certificate(const Bytes& file, Certificate* out); // PEM or DER
// The server's certificate for `n`, `e`, signed by `issuer` through `sign` (SHA-1 with RSA, PKCS #1 v1.5).
Bytes make_certificate(const Bytes& n, const Bytes& e, const Certificate& issuer, const Bytes& serial,
                       const std::function<Bytes(const std::array<uint8_t, 20>& digest)>& sign);

} // namespace pv::app::wfc
