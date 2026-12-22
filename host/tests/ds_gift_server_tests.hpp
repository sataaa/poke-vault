// The local Mystery Gift service for Generation 5 games: names, the secure connection (with a made-up DS on
// the other side), the sign-in, the list and the gift, the friend service, certificates. Everything here is
// made up. Included by test_main.cpp.
#pragma once

#include "app/DsGiftServer.hpp"
#include "app/Gen45Save.hpp"
#include "platform/Sha1.hpp"

namespace ds_gift_server_tests {

namespace wfc = pv::app::wfc;
using Bytes = wfc::Bytes;

inline Bytes bytes(const std::string& s) { return Bytes(s.begin(), s.end()); }
inline Bytes hex(const std::string& s) {
    Bytes b;
    for (size_t i = 0; i + 1 < s.size(); i += 2) b.push_back((uint8_t)std::stoi(s.substr(i, 2), nullptr, 16));
    return b;
}
inline Bytes sha(const Bytes& b) {
    pv::platform::Sha1 h;
    h.update(b.data(), b.size());
    const auto d = h.finish();
    return Bytes(d.begin(), d.end());
}
inline Bytes md(const Bytes& b) {
    const auto d = wfc::md5(b.data(), b.size());
    return Bytes(d.begin(), d.end());
}
inline Bytes cat(std::initializer_list<Bytes> parts) {
    Bytes out;
    for (const Bytes& p : parts) out.insert(out.end(), p.begin(), p.end());
    return out;
}

inline void test_basics() {
    CHECK(wfc::md5_hex("") == "d41d8cd98f00b204e9800998ecf8427e" && wfc::md5_hex("abc") == "900150983cd24fb0d6963f7d28e17f72");
    CHECK(wfc::md5_hex(std::string(80, '1') ) == wfc::md5_hex(std::string(80, '1')) &&
          wfc::md5_hex("12345678901234567890123456789012345678901234567890123456789012345678901234567890") == "57edf4a22be3c955ac49da2e2107b67a");
    wfc::Rc4 rc(bytes("Key"));
    Bytes t = bytes("Plaintext");
    rc.apply(t.data(), t.size());
    CHECK(t == hex("bbf316e8d940af0ad3"));

    Bytes q = hex("123401000001000000000000");
    for (const char* part : {"nas", "nintendowifi", "net"}) {
        q.push_back((uint8_t)std::strlen(part));
        q.insert(q.end(), part, part + std::strlen(part));
    }
    for (int b : {0, 0, 1, 0, 1}) q.push_back((uint8_t)b);
    const Bytes a = wfc::dns_reply(q.data(), q.size());
    CHECK(a.size() == q.size() + 16 && a[0] == 0x12 && a[2] == 0x81 && a[7] == 1 && Bytes(a.end() - 4, a.end()) == hex("0a400001"));
    for (size_t n = 0; n < q.size(); n++) CHECK(wfc::dns_reply(q.data(), n).empty());
    q[2] = 0x81; // an answer, not a question
    CHECK(wfc::dns_reply(q.data(), q.size()).empty());
    CHECK(wfc::status_reply((const uint8_t*)"\x09xxxx", 5) == hex("fefd0900000000") && wfc::status_reply((const uint8_t*)"\x03", 1).empty());

    const Bytes w = wfc::wifi_settings();
    CHECK(w.size() == 2304 && w[1536 + 0xE7] == 0 && w[1792 + 0xE7] == 0xFF && w[0xE7] == 0xFF);
    CHECK(w[1536 + 0xC8] == 10 && w[1536 + 0xC9] == 64 && w[1536 + 0xCB] == 1);
}

// The DS's side. The secret goes through a pretend RSA: the bytes turned over.
struct Ds {
    bool with_sha = true;
    Bytes said, master, mac_out, mac_in, client = Bytes(32, 7), server;
    wfc::Rc4 rc_out, rc_in;
    uint64_t seq_out = 0, seq_in = 0;
    bool locked_out = false, locked_in = false;

    Bytes digest(const Bytes& b) const { return with_sha ? sha(b) : md(b); }
    Bytes mac(const Bytes& k, uint64_t seq, uint8_t type, const Bytes& d) const {
        const size_t pad = with_sha ? 40 : 48;
        const Bytes head{0, 0, 0, 0, 0, 0, 0, (uint8_t)seq, type, (uint8_t)(d.size() >> 8), (uint8_t)d.size()};
        return digest(cat({k, Bytes(pad, 0x5C), digest(cat({k, Bytes(pad, 0x36), head, d}))}));
    }
    Bytes record(uint8_t type, Bytes d) {
        if (locked_out) {
            d = cat({d, mac(mac_out, seq_out++, type, d)});
            rc_out.apply(d.data(), d.size());
        }
        return cat({Bytes{type, 3, 0, (uint8_t)(d.size() >> 8), (uint8_t)d.size()}, d});
    }
    Bytes handshake(uint8_t type, const Bytes& body) {
        const Bytes m = cat({Bytes{type, 0, (uint8_t)(body.size() >> 8), (uint8_t)body.size()}, body});
        said = cat({said, m});
        return record(22, m);
    }
    Bytes finished(const char* who) const {
        const Bytes w(who, who + 4);
        return cat({md(cat({master, Bytes(48, 0x5C), md(cat({said, w, master, Bytes(48, 0x36)}))})),
                    sha(cat({master, Bytes(40, 0x5C), sha(cat({said, w, master, Bytes(40, 0x36)}))}))});
    }
    // The next record of `in`, opened.
    bool take(Bytes& in, uint8_t* type, Bytes* d) {
        if (in.size() < 5) return false;
        const size_t n = (size_t)in[3] << 8 | in[4];
        if (in.size() < 5 + n) return false;
        *type = in[0];
        d->assign(in.begin() + 5, in.begin() + 5 + (ptrdiff_t)n);
        in.erase(in.begin(), in.begin() + 5 + (ptrdiff_t)n);
        if (locked_in) {
            rc_in.apply(d->data(), d->size());
            const size_t h = with_sha ? 20 : 16;
            const Bytes got(d->end() - (ptrdiff_t)h, d->end());
            d->resize(d->size() - h);
            CHECK(got == mac(mac_in, seq_in++, *type, *d));
        }
        return true;
    }
};

inline wfc::Ssl3::Keys pretend_keys() {
    wfc::Ssl3::Keys k;
    k.chain = {bytes("leaf certificate"), bytes("the one that signed it")};
    k.decrypt = [](const Bytes& in, Bytes* out) {
        out->assign(in.rbegin(), in.rend());
        return in.size() == 48;
    };
    k.random = [](uint8_t* p, size_t n) { std::memset(p, 9, n); };
    return k;
}

inline void connect(wfc::Ssl3& s, Ds& ds, bool good = true) {
    auto feed = [&](const Bytes& b) {
        for (const uint8_t c : b) s.feed(&c, 1); // in the smallest pieces
    };
    feed(ds.handshake(1, cat({hex("0300"), ds.client, hex("00"), ds.with_sha ? hex("000400040005") : hex("00020004"), hex("0100")})));
    Bytes in = s.take_out(), d;
    uint8_t type = 0;
    std::vector<Bytes> got;
    while (ds.take(in, &type, &d)) {
        CHECK(type == 22);
        ds.said = cat({ds.said, d});
        got.push_back(d);
    }
    CHECK(got.size() == 3 && got[0][0] == 2 && got[1][0] == 11 && got[2][0] == 14);
    if (got.size() != 3) return;
    ds.server.assign(got[0].begin() + 6, got[0].begin() + 38);
    CHECK(got[0][40] == (ds.with_sha ? 5 : 4)); // the stronger check when the game offers both
    const Bytes pre(48, 3);
    feed(ds.handshake(16, pre));
    auto spread = [&](const Bytes& k, const Bytes& a, const Bytes& b, int n) {
        Bytes out;
        for (int i = 0; i < n; i++) out = cat({out, md(cat({k, sha(cat({Bytes((size_t)i + 1, (uint8_t)('A' + i)), k, a, b}))}))});
        return out;
    };
    ds.master = spread(pre, ds.client, ds.server, 3);
    const Bytes k = spread(ds.master, ds.server, ds.client, 6);
    const size_t h = ds.with_sha ? 20 : 16;
    auto part = [&](size_t from, size_t n) { return Bytes(k.begin() + (ptrdiff_t)from, k.begin() + (ptrdiff_t)(from + n)); };
    ds.mac_out = part(0, h), ds.mac_in = part(h, h);
    ds.rc_out = wfc::Rc4(part(2 * h, 16)), ds.rc_in = wfc::Rc4(part(2 * h + 16, 16));
    feed(ds.record(20, Bytes{1}));
    ds.locked_out = true;
    Bytes fin = ds.finished("CLNT");
    if (!good) fin[0] ^= 1;
    feed(ds.handshake(20, fin));
    if (!good) return;
    in = s.take_out();
    CHECK(ds.take(in, &type, &d) && type == 20);
    ds.locked_in = true;
    const Bytes want = ds.finished("SRVR");
    CHECK(ds.take(in, &type, &d) && type == 22 && Bytes(d.begin() + 4, d.end()) == want);
}

inline void test_secure() {
    for (const bool with_sha : {true, false}) {
        wfc::Ssl3 s(pretend_keys());
        Ds ds;
        ds.with_sha = with_sha;
        connect(s, ds);
        CHECK(s.open());
        const Bytes ask = ds.record(23, bytes("POST /ac")), more = ds.record(23, bytes(" HTTP"));
        s.feed(ask.data(), ask.size());
        s.feed(more.data(), more.size());
        CHECK(s.take_plain() == "POST /ac HTTP" && s.take_plain().empty());
        s.send(std::string(9000, 'x')); // two records
        Bytes in = s.take_out(), d, all;
        uint8_t type = 0;
        while (ds.take(in, &type, &d)) all = cat({all, d});
        CHECK(type == 23 && all == Bytes(9000, 'x'));
        s.close();
        CHECK(s.ended() && s.error().empty() && !s.take_out().empty());
    }
    // A wrong check, no cipher in common, something else altogether, a changed record.
    wfc::Ssl3 bad(pretend_keys());
    Ds ds;
    connect(bad, ds, false);
    CHECK(bad.ended() && !bad.open() && !bad.error().empty());
    wfc::Ssl3 none(pretend_keys());
    Ds other;
    const Bytes hi = other.handshake(1, cat({hex("0300"), other.client, hex("00"), hex("0002000a"), hex("0100")}));
    none.feed(hi.data(), hi.size());
    CHECK(none.ended());
    wfc::Ssl3 plain(pretend_keys());
    plain.feed((const uint8_t*)"GET / HTTP/1.1\r\n", 16);
    CHECK(plain.ended());
    wfc::Ssl3 changed(pretend_keys());
    Ds third;
    connect(changed, third);
    Bytes r = third.record(23, bytes("hello"));
    r[7] ^= 1;
    changed.feed(r.data(), r.size());
    CHECK(changed.ended() && changed.take_plain().empty());
}

inline Bytes made_up_gift() {
    Bytes f(wfc::kGen5GiftSize, 0);
    f[0xB0] = 44, f[0xCE] = 0x30; // card 44, Black and White
    const uint16_t sum = pv::app::gen45::crc16(f.data(), 0x2CE);
    f[0x2CE] = (uint8_t)sum, f[0x2CF] = (uint8_t)(sum >> 8);
    return f;
}

inline wfc::Request ask(const std::string& path, const std::string& body) {
    std::string b = "POST " + path + " HTTP/1.0\r\nHost: NAS.nintendowifi.net\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    wfc::Request r;
    for (const size_t cut : {(size_t)3, b.size() - 1}) {
        std::string some = b.substr(0, cut);
        CHECK(body.empty() || wfc::take_request(some, &r) == 0);
    }
    CHECK(wfc::take_request(b, &r) == 1 && b.empty() && r.path == path && r.host == "nas.nintendowifi.net");
    return r;
}

inline void test_service() {
    const wfc::Offer offer{"gift.myg", made_up_gift()};
    CHECK(wfc::gen5_gift_ok(offer.file) && wfc::gen5_gift_games(offer.file) == 0x300000 && wfc::gen5_gift_card(offer.file) == 44);
    Bytes broken = offer.file;
    broken[5] ^= 1;
    CHECK(!wfc::gen5_gift_ok(broken) && !wfc::gen5_gift_ok({}) && !wfc::gen5_gift_ok(Bytes(720)));
    // "bG9naW4*" is "login"; the padding is the service's own.
    const wfc::Request login = ask("/ac", "action=bG9naW4*&gsbrcd=");
    CHECK(login.fields.at("action") == "login");
    const std::string in = wfc::answer(login, offer, "20111203120000", std::string(60, 'a'));
    CHECK(in.find("returncd=MDAx") != std::string::npos && in.find("datetime=MjAxMTEyMDMxMjAwMDA*") != std::string::npos && in.find("\r\n\r\n") != std::string::npos);
    CHECK(wfc::answer(ask("/ac", "action=U1ZDTE9D"), offer, "", "").find("svchost=bmFzLm5pbnRlbmRvd2lmaS5uZXQ*") != std::string::npos);
    CHECK(wfc::answer(ask("/download", "action=Y291bnQ*"), offer, "", "").ends_with("\r\n\r\n1"));
    CHECK(wfc::answer(ask("/download", "action=bGlzdA**&attr1=TVlTVEVSWQ**"), offer, "", "").ends_with("\r\n\r\ngift.myg\t\tMYSTERY\t00300000\t\t720\r\n"));
    const wfc::Request get = ask("/download", "action=Y29udGVudHM*&contents=Z2lmdC5teWc*");
    CHECK(wfc::fetches_gift(get, offer) && wfc::answer(get, offer, "", "").ends_with(std::string(offer.file.begin(), offer.file.end())));
    const wfc::Request other = ask("/download", "action=Y29udGVudHM*&contents=Li4vYQ**");
    CHECK(!wfc::fetches_gift(other, offer) && wfc::answer(other, offer, "", "").ends_with("Content-Length: 0\r\nConnection: close\r\n\r\n"));
    CHECK(wfc::answer(ask("/", ""), offer, "", "").ends_with("\r\n\r\nok")); // the connection test
    wfc::Request r;
    for (const char* no : {"nonsense\r\n\r\n", "POST / HTTP/1.1\r\nContent-Length: 9999999\r\n\r\n", "POST / HTTP/1.1\r\nContent-Length: -1\r\n\r\n"}) {
        std::string b = no;
        CHECK(wfc::take_request(b, &r) == -1);
    }

    wfc::Profile p;
    CHECK(p.hello().ends_with("\\final\\"));
    CHECK(p.feed("\\login\\\\challenge\\xyz\\authtoken\\NDSabc\\id\\1\\fin").empty());
    const std::string a = p.feed("al\\\\updatepro\\\\firstname\\one\\lastname\\two\\final\\");
    const std::string h = wfc::md5_hex("A1B2C3D4");
    CHECK(a.find("\\proof\\" + wfc::md5_hex(h + std::string(48, ' ') + "NDSabc" + "ABCDEFGHIJ" + "xyz" + h) + "\\") != std::string::npos);
    const std::string mine = p.feed("\\getprofile\\\\sesskey\\1\\profileid\\1001\\id\\3\\final\\");
    CHECK(mine.find("\\firstname\\one\\lastname\\two\\") != std::string::npos && mine.find("\\id\\3\\final\\") != std::string::npos);
    CHECK(!p.ended() && p.feed("\\logout\\\\final\\").empty() && p.ended());
}

inline void test_certificates() {
    // A made-up RSA key as a file: only its shape is read here.
    auto num = [](const Bytes& v) { return cat({Bytes{2, (uint8_t)(v.size() + 1), 0}, v}); };
    const Bytes n(80, 0xC1), e = hex("010001"), d(80, 0x55), p(40, 0xE1), q(40, 0xD1);
    const Bytes ints = cat({hex("020100"), num(n), num(e), num(d), num(p), num(q), num(d), num(d), num(d)});
    const Bytes der = cat({Bytes{0x30, 0x82, (uint8_t)(ints.size() >> 8), (uint8_t)ints.size()}, ints});
    wfc::RsaKey k;
    CHECK(wfc::parse_private_key(der, &k) && k.n == n && k.e == e && k.d == d && k.p == p && k.q == q);
    const Bytes inner = cat({Bytes{4, 0x82, (uint8_t)(der.size() >> 8), (uint8_t)der.size()}, der});
    const Bytes body = cat({hex("020100"), hex("300d06092a864886f70d0101010500"), inner});
    CHECK(wfc::parse_private_key(cat({Bytes{0x30, 0x82, (uint8_t)(body.size() >> 8), (uint8_t)body.size()}, body}), &k) && k.q == q);
    for (size_t cut = 0; cut < der.size(); cut += 7) CHECK(!wfc::parse_private_key(Bytes(der.begin(), der.begin() + (ptrdiff_t)cut), &k));
    const Bytes locked = bytes("-----BEGIN RSA PRIVATE KEY-----\nProc-Type: 4,ENCRYPTED\n\nAAAA\n-----END RSA PRIVATE KEY-----\n");
    CHECK(!wfc::parse_private_key(locked, &k) && wfc::key_is_encrypted(locked) && !wfc::key_is_encrypted(der));

    // One certificate signs the next: each is read back with its names and key.
    auto sign = [](const std::array<uint8_t, 20>& h) { return cat({Bytes(108, 1), Bytes(h.begin(), h.end())}); };
    wfc::Certificate top;
    top.subject = hex("300d310b3009060355040a13024142");
    const Bytes first = wfc::make_certificate(n, e, top, hex("01"), sign);
    wfc::Certificate c;
    CHECK(wfc::parse_certificate(first, &c) && c.common_name == wfc::kServerName && c.n == n && c.e == e && c.der == first);
    CHECK(wfc::parse_certificate(wfc::make_certificate(p, e, c, hex("9f"), sign), &c) && c.n == p);
    for (size_t cut = 0; cut < first.size(); cut += 5) CHECK(!wfc::parse_certificate(Bytes(first.begin(), first.begin() + (ptrdiff_t)cut), &c));
    CHECK(wfc::make_certificate(n, e, top, hex("01"), [](const std::array<uint8_t, 20>&) { return Bytes{}; }).empty());
}

// The save's own record of the cards it received: masked, summed, in two copies.
inline void test_received() {
    namespace g = pv::app::gen45;
    for (const g::Layout l : {g::Layout::BlackWhite, g::Layout::Black2White2}) {
        Bytes s(g::kSaveSize, 0);
        auto fill = [&](size_t at, std::initializer_list<int> cards) {
            Bytes b(0xA94, 0);
            for (const int c : cards) b[(size_t)c / 8] |= (uint8_t)(1 << c % 8);
            uint32_t x = 0x12345678;
            for (int i = 0; i < 4; i++) b[0xA90 + (size_t)i] = (uint8_t)(x >> (8 * i));
            for (size_t i = 0; i < 0xA90; i += 2) {
                x = x * 0x41C64E6Du + 0x6073u;
                b[i] ^= (uint8_t)(x >> 16), b[i + 1] ^= (uint8_t)(x >> 24);
            }
            std::copy(b.begin(), b.end(), s.begin() + (ptrdiff_t)at);
            const uint16_t sum = g::crc16(b.data(), b.size());
            s[at + 0xA96] = (uint8_t)sum, s[at + 0xA97] = (uint8_t)(sum >> 8);
        };
        CHECK(g::received_cards(s, l).empty());
        const size_t back = 0x1C800 + g::geometry(l).backup;
        fill(back, {28});
        CHECK(g::received_cards(s, l) == std::vector<int>{28}); // the first copy is not whole
        fill(0x1C800, {1, 28, 2047});
        CHECK((g::received_cards(s, l) == std::vector<int>{1, 28, 2047}));
        CHECK(g::received_cards(s, g::Layout::Platinum).empty() && g::received_cards(Bytes(100), l).empty());
    }
}

// A Generation 4 card: the served file is its page's head and the whole of it, its Pokémon scrambled.
inline void test_gen4_card() {
    Bytes card(wfc::kGen4CardSize, 0);
    for (size_t i = 0x104; i < 0x150; i++) card[i] = (uint8_t)i;
    card[0x14C] = 0x80, card[0x14D] = 0x01, card[0x150] = 53; // HeartGold and SoulSilver, card 53
    CHECK(wfc::gen4_gift(card).empty()); // no gift in it
    card[0] = 3;                         // an item: as it is
    Bytes served = wfc::gen4_gift(card);
    CHECK(served.size() == wfc::kGen4GiftSize && wfc::served_card(served) == 53 && wfc::served_gift(card) == served);
    CHECK(std::equal(served.begin(), served.begin() + 80, card.begin() + 0x104) && std::equal(card.begin(), card.end(), served.begin() + 80));
    // A Pokémon: each block one letter, the word 3 << 13 puts them in the order A, C, D, B.
    card[0] = 1;
    uint8_t* p = &card[8];
    p[1] = 0x60;
    for (size_t i = 0; i < 128; i++) p[8 + i] = (uint8_t)("ABCD"[i / 32]);
    uint16_t sum = 0;
    for (size_t i = 0; i < 128; i += 2) sum = (uint16_t)(sum + (p[8 + i] | p[9 + i] << 8));
    p[6] = (uint8_t)sum, p[7] = (uint8_t)(sum >> 8);
    served = wfc::gen4_gift(card);
    CHECK(served.size() == wfc::kGen4GiftSize);
    if (served.size() == wfc::kGen4GiftSize) {
        std::string order, party;
        uint32_t x = sum;
        for (size_t i = 0; i < 228; i += 2) {
            if (i == 128) x = 0x6000;
            x = x * 0x41C64E6Du + 0x6073u;
            const char a = (char)(served[96 + i] ^ (uint8_t)(x >> 16)), b = (char)(served[97 + i] ^ (uint8_t)(x >> 24));
            (i < 128 ? order : party) += {a, b};
        }
        CHECK(order == std::string(32, 'A') + std::string(32, 'C') + std::string(32, 'D') + std::string(32, 'B') && party == std::string(100, '\0'));
        const Bytes again(served.begin() + 80, served.end()); // scrambled already: the same file
        CHECK(wfc::gen4_gift(again) == served);
        Bytes broken = again;
        broken[20] ^= 1;
        CHECK(wfc::gen4_gift(broken).empty() && wfc::gen4_gift(Bytes(855)).empty());
        const wfc::Offer offer{"gift.myg", served};
        CHECK(wfc::answer(ask("/download", "action=bGlzdA**"), offer, "", "").ends_with("\r\n\r\ngift.myg\t\t\t\t\t936\r\n"));
    }
}

inline void test_ds_gift_server() {
    test_gen4_card();
    test_basics();
    test_secure();
    test_service();
    test_certificates();
    test_received();
}

} // namespace ds_gift_server_tests
