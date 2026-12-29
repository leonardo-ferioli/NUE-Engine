// What the network itself answers, without a socket: ARP, DHCP, echoes, names; and packets that are not what they should be.
#include "guest.hpp"
#include "nue_test.h"
#include "usernet/dhcp.hpp"
#include "usernet/igmp.hpp"

#include <algorithm>
#include <utility>

using namespace guest;

namespace {
Bytes question(uint32_t sender, uint32_t wanted) {
    Bytes a;
    put16(a, 1);
    put16(a, 0x0800);
    put8(a, 6);
    put8(a, 4);
    put16(a, 1);
    put(a, kSelfMac);
    put32(a, sender);
    a.insert(a.end(), 6, 0);
    put32(a, wanted);
    return a;
}

Bytes dhcp_message(uint8_t type, uint32_t wanted = 0, uint32_t server = 0, uint32_t has = 0, bool to_all = false) {
    Bytes m = {1, 1, 6, 0, 0xCA, 0xFE, 0xBA, 0xBE, 0, 3};
    put16(m, to_all ? 0x8000 : 0);
    put32(m, has);
    m.resize(28);
    put(m, kSelfMac);
    m.resize(236);
    put32(m, 0x63825363);
    if (type) { put8(m, 53); put8(m, 1); put8(m, type); }
    if (wanted) { put8(m, 50); put8(m, 4); put32(m, wanted); }
    if (server) { put8(m, 54); put8(m, 4); put32(m, server); }
    put8(m, 55);                                             // what it would like to know: it gets all there is
    put8(m, 3);
    put8(m, 1); put8(m, 3); put8(m, 6);
    put8(m, 255);
    return m;
}
uint32_t option(View message, uint8_t which) {               // 0xFFFFFFFF: not there
    for (size_t i = 240; i + 1 < message.size() && message[i] != 255;) {
        if (!message[i]) { ++i; continue; }
        if (message[i] == which) return message[i + 1] == 1 ? message[i + 2] : get32(&message[i + 2]);
        i += 2 + size_t(message[i + 1]);
    }
    return 0xFFFFFFFF;
}

Bytes echo(uint16_t number, std::string_view data) {
    Bytes m = {8, 0, 0, 0, 0x12, 0x34};
    put16(m, number);
    put(m, bytes(data));
    set16(&m[2], checksum(sum(m)));
    return m;
}

Bytes name_question(uint16_t id, std::string_view name, uint16_t type = 1) {
    Bytes m;
    put16(m, id);
    put16(m, 0x0100);
    put16(m, 1);
    put16(m, 0);
    put32(m, 0);
    while (!name.empty()) {
        const std::string_view part = name.substr(0, name.find('.'));
        put8(m, uint32_t(part.size()));
        put(m, bytes(part));
        name.remove_prefix(std::min(name.size(), part.size() + 1));
    }
    put8(m, 0);
    put16(m, type);
    put16(m, 1);
    return m;
}
}  // namespace

TEST_CASE(who_has) {
    Guest g;
    Frame f;
    g.frame(0x0806, question(kSelf, kGateway), kAll);
    CHECK(g.next(f));
    CHECK_EQ(f.type(), 0x0806u);
    CHECK(text(f.to()) == text(kSelfMac));
    const View a = f.data();
    CHECK_EQ(get16(&a[6]), 2u);
    CHECK(text(a.subspan(8, 6)) == text(kMac));
    CHECK_EQ(get32(&a[14]), kGateway);
    CHECK(text(a.subspan(18, 6)) == text(kSelfMac));
    CHECK_EQ(get32(&a[24]), kSelf);

    g.frame(0x0806, question(kSelf, 0x08080808), kAll);      // everybody is there
    CHECK(g.next(f));
    CHECK_EQ(get32(&f.data()[14]), 0x08080808u);
    g.frame(0x0806, question(0, kSelf), kAll);               // is it free? It is
    g.frame(0x0806, question(kSelf, kSelf), kAll);
    g.frame(0x0806, bytes("not ARP at all, though it is long enough"), kAll);
    CHECK(g.silent());
}

TEST_CASE(address) {
    Guest g;
    g.address = 0;
    Frame f;
    Packet p;
    Datagram d;
    g.udp(68, 0xFFFFFFFF, 67, dhcp_message(1, 0, 0, 0, true));
    CHECK(g.next(f) && read(f, p, d));
    CHECK(text(f.to()) == text(kAll));
    CHECK_EQ(p.from, kGateway);
    CHECK_EQ(p.to, 0xFFFFFFFFu);
    CHECK_EQ(d.from, 67u);
    CHECK_EQ(d.to, 68u);
    CHECK(d.data.size() >= 300);
    CHECK_EQ(d.data[0], 2u);
    CHECK_EQ(get32(&d.data[4]), 0xCAFEBABEu);
    CHECK_EQ(get32(&d.data[16]), kSelf);
    CHECK(text(d.data.subspan(28, 6)) == text(kSelfMac));
    CHECK_EQ(option(d.data, 53), 2u);
    CHECK_EQ(option(d.data, 54), kGateway);
    CHECK_EQ(option(d.data, 1), 0xFFFFFF00u);
    CHECK_EQ(option(d.data, 3), kGateway);
    CHECK_EQ(option(d.data, 6), kGateway);
    CHECK_EQ(option(d.data, 28), 0x0A0000FFu);
    CHECK(option(d.data, 51) >= 3600 && option(d.data, 58) < option(d.data, 59) && option(d.data, 59) < option(d.data, 51));

    g.udp(68, 0xFFFFFFFF, 67, dhcp_message(3, kSelf, kGateway));                 // it can hear its address before it has it
    CHECK(g.next(f) && read(f, p, d));
    CHECK(text(f.to()) == text(kSelfMac));
    CHECK_EQ(p.to, kSelf);
    CHECK_EQ(option(d.data, 53), 5u);

    g.udp(68, 0xFFFFFFFF, 67, dhcp_message(3, 0xC0A80064));  // the address of another place
    CHECK(g.next(f) && read(f, p, d));
    CHECK_EQ(option(d.data, 53), 6u);
    CHECK_EQ(p.to, 0xFFFFFFFFu);
    CHECK_EQ(get32(&d.data[16]), 0u);

    g.address = kSelf;                                       // half the time is over: it asks its server alone
    g.udp(68, kGateway, 67, dhcp_message(3, 0, 0, kSelf));
    CHECK(g.next(f) && read(f, p, d));
    CHECK_EQ(p.to, kSelf);
    CHECK_EQ(option(d.data, 53), 5u);

    g.udp(68, kGateway, 67, dhcp_message(8, 0, 0, kSelf));   // it only wants to know the rest
    CHECK(g.next(f) && read(f, p, d));
    CHECK_EQ(option(d.data, 53), 5u);
    CHECK_EQ(get32(&d.data[16]), 0u);
    CHECK_EQ(option(d.data, 51), 0xFFFFFFFFu);
    CHECK_EQ(option(d.data, 6), kGateway);

    g.udp(68, 0xFFFFFFFF, 67, dhcp_message(0));              // BOOTP
    CHECK(g.next(f) && read(f, p, d));
    CHECK_EQ(option(d.data, 53), 0xFFFFFFFFu);
    CHECK_EQ(get32(&d.data[16]), kSelf);

    g.udp(68, 0xFFFFFFFF, 67, dhcp_message(3, kSelf, 0x0A000009));               // somebody else's
    g.udp(68, 0xFFFFFFFF, 67, dhcp_message(7, 0, kGateway, kSelf));
    Bytes cut = dhcp_message(1);
    cut.resize(244);
    cut[243] = 200;
    g.udp(68, 0xFFFFFFFF, 67, cut);
    CHECK(g.silent());
}

// In the host's own network: the host's address, and the gateway that the host has.
TEST_CASE(address_of_the_host) {
    Place place;
    place.reach = Reach::LocalNetwork;
    place.guest = place.host = 0xC0A80117;
    place.mask = 0xFFFFF000;
    place.gateway = 0xC0A80101;
    Guest g(place);
    g.address = 0;
    Frame f;
    Packet p;
    Datagram d;
    g.udp(68, 0xFFFFFFFF, 67, dhcp_message(1));
    CHECK(g.next(f) && read(f, p, d));
    CHECK_EQ(p.from, place.gateway);
    CHECK_EQ(p.to, place.guest);
    CHECK_EQ(get32(&d.data[16]), place.guest);
    CHECK_EQ(option(d.data, 1), place.mask);
    CHECK_EQ(option(d.data, 3), place.gateway);
    CHECK_EQ(option(d.data, 28), 0xC0A80FFFu);
    g.address = place.guest;
    g.udp(1055, place.gateway, 53, name_question(1, "www.example.com"));         // the name server is still ours, and asks nobody at this reach
    CHECK(g.next(f) && read(f, p, d) && (d.data[3] & 0x0F) == 3);
}

TEST_CASE(is_somebody_there) {
    Guest g;
    Frame f;
    Packet p;
    g.ip(kGateway, kIcmp, echo(7, "abcdefg"));
    CHECK(g.wait(f) && read(f, p));
    CHECK_EQ(p.from, kGateway);
    CHECK_EQ(p.to, kSelf);
    CHECK_EQ(p.protocol, kIcmp);
    CHECK_EQ(checksum(sum(p.data)), 0u);
    Bytes same = echo(7, "abcdefg");
    same[0] = 0;
    CHECK(p.data.size() == same.size() && text(p.data.subspan(4)) == text(View(same).subspan(4)) && p.data[0] == 0);

    g.ip(0x08080808, kIcmp, echo(8, "far away"));            // not with this reach
    CHECK(g.wait(f) && read(f, p));
    CHECK_EQ(p.from, kGateway);
    CHECK(p.data.size() == 8 + 20 + 8 && p.data[0] == 3 && p.data[1] == 0);
    CHECK_EQ(checksum(sum(p.data)), 0u);
    CHECK_EQ(get32(&p.data[8 + 16]), 0x08080808u);           // the packet it is about, and the beginning of what was in it
    CHECK_EQ(get16(&p.data[28 + 6]), 8u);

    Bytes wrong = echo(9, "abc");
    wrong[9] ^= 1;
    g.ip(kGateway, kIcmp, wrong);
    CHECK(g.silent());
}

TEST_CASE(names) {
    Guest g;
    Frame f;
    Packet p;
    Datagram d;
    const auto ask = [&](const Bytes& q) {
        g.udp(1055, kGateway, 53, q);
        CHECK(g.wait(f) && read(f, p, d));
        CHECK_EQ(p.from, kGateway);
        CHECK_EQ(d.from, 53u);
        CHECK_EQ(d.to, 1055u);
        CHECK_EQ(get16(&d.data[0]), get16(&q[0]));
        CHECK(d.data[2] == 0x81);
        return uint32_t(d.data[3] & 0x0F);
    };
    const Bytes q = name_question(0x4711, "localhost");
    CHECK_EQ(ask(q), 0u);
    CHECK_EQ(get16(&d.data[4]), 1u);
    CHECK_EQ(get16(&d.data[6]), 1u);
    CHECK_EQ(d.data.size(), q.size() + 16);
    CHECK(text(d.data.subspan(12, q.size() - 12)) == text(View(q).subspan(12)));
    CHECK_EQ(get32(&d.data[q.size()]), 0xC00C0001u);
    CHECK_EQ(get16(&d.data[q.size() + 10]), 4u);
    CHECK_EQ(get32(&d.data[q.size() + 12]), kGateway);       // this machine is there for the guest

    CHECK_EQ(ask(name_question(1, "10.1.2.3")), 0u);         // a number as a name
    CHECK_EQ(get32(&d.data[d.data.size() - 4]), 0x0A010203u);
    CHECK_EQ(ask(name_question(2, "www.example.com")), 3u);  // nobody was asked
    CHECK_EQ(get16(&d.data[6]), 0u);
    CHECK_EQ(ask(name_question(3, "localhost", 28)), 0u);    // IPv6
    CHECK_EQ(get16(&d.data[6]), 0u);
    CHECK_EQ(ask(name_question(4, "localhost", 15)), 4u);
    Bytes cut = name_question(5, "localhost");
    cut.resize(16);
    CHECK_EQ(ask(cut), 1u);
    CHECK_EQ(d.data.size(), size_t(12));
}

TEST_CASE(pieces) {                                          // an echo that is longer than a frame, and its answer
    Guest g;
    std::string data(4000, 'x');
    for (size_t i = 0; i < data.size(); ++i) data[i] = char('a' + i % 23);
    const Bytes whole = echo(1, data);
    const auto send = [&](size_t from, size_t to) {
        g.frame(0x0800, Guest::packet(kSelf, kGateway, kIcmp, View(whole).subspan(from, to - from), 77, uint32_t(from / 8) | (to < whole.size() ? 0x2000 : 0)));
    };
    send(2960, whole.size());                                // in no order, one of them twice
    send(0, 1480);
    send(0, 1480);
    CHECK(g.silent());
    send(1480, 2960);
    Frame f;
    Packet p;
    Bytes back(whole.size());
    size_t have = 0;
    uint32_t id = 0;
    while (have < whole.size() && g.wait(f)) {
        CHECK(f.whole.size() <= 1514);
        CHECK(read(f, p));
        if (!have) id = p.id;
        CHECK_EQ(p.id, id);
        CHECK_EQ(p.offset, have);
        CHECK_EQ(p.more, have + p.data.size() < whole.size());
        if (p.offset + p.data.size() > back.size()) break;
        std::copy(p.data.begin(), p.data.end(), back.begin() + std::ptrdiff_t(p.offset));
        have += p.data.size();
    }
    CHECK_EQ(have, whole.size());
    CHECK_EQ(checksum(sum(back)), 0u);
    CHECK(text(View(back).subspan(4)) == text(View(whole).subspan(4)));
}

TEST_CASE(what_is_wrong) {
    Guest g;
    g.frame(0x86DD, bytes("IPv6"));
    g.frame(0x0100, bytes("a length, not a type"));
    g.frame(0x0800, bytes("not an IP packet"));
    Bytes p = Guest::packet(kSelf, kGateway, kIcmp, echo(1, "abc"));
    p[8] ^= 1;                                               // the header's checksum
    g.frame(0x0800, p);
    g.ip(kGateway, 99, bytes("a protocol without a name"));
    g.ip(0x7F000001, kIcmp, echo(2, "its own loopback"));
    Bytes d = Guest::datagram(kSelf, 5, kGateway, 53, name_question(1, "localhost"));
    d[20] ^= 1;
    g.ip(kGateway, kUdp, d);
    g.network.transmit(bytes("short"));
    CHECK(g.silent());
}

TEST_CASE(groups) {
    std::vector<std::pair<uint32_t, bool>> heard;
    const auto hear = [&](uint32_t group, bool in) { heard.emplace_back(group, in); };
    const auto message = [](Bytes m) {
        set16(&m[2], checksum(sum(m)));
        return m;
    };
    CHECK(igmp(message({0x16, 0, 0, 0, 239, 1, 2, 3}), hear));
    CHECK(igmp(message({0x17, 0, 0, 0, 239, 1, 2, 3}), hear));
    CHECK(igmp(message({0x22, 0, 0, 0, 0, 0, 0, 2, 4, 0, 0, 0, 239, 1, 2, 4, 3, 0, 0, 0, 239, 1, 2, 5}), hear));
    CHECK(!igmp(message({0x11, 0, 0, 0, 0, 0, 0, 0}), hear));                    // a question, which only a router asks
    CHECK(!igmp(Bytes{0x16, 0, 0, 0, 239, 1, 2, 3}, hear));
    const std::vector<std::pair<uint32_t, bool>> want = {{0xEF010203, true}, {0xEF010203, false}, {0xEF010204, true}, {0xEF010205, false}};
    CHECK(heard == want);
}

TEST_MAIN_BEGIN
RUN(who_has);
RUN(address);
RUN(address_of_the_host);
RUN(is_somebody_there);
RUN(names);
RUN(pieces);
RUN(what_is_wrong);
RUN(groups);
TEST_MAIN_END
