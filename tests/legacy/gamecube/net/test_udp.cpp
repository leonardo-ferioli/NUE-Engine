// The guest's datagrams against sockets of this machine.
#include "guest.hpp"
#include "loopback.hpp"
#include "nue_test.h"

#include <set>

using namespace guest;
using loopback::Address;
using loopback::Error;
using loopback::Socket;
using loopback::Type;

namespace {
std::string heard(Guest& g, uint16_t& from, uint16_t& to) {  // the next datagram for the guest
    Frame f;
    Packet p;
    Datagram d;
    const bool good = g.wait(f) && read(f, p, d);
    CHECK(good);
    if (!good) return {};
    CHECK_EQ(p.from, kGateway);
    CHECK_EQ(p.to, g.address);
    from = d.from;
    to = d.to;
    return text(d.data);
}
}  // namespace

TEST_CASE(echo) {
    Guest g;
    uint16_t port = 0, from = 0, to = 0;
    Socket server = loopback::open(Type::Datagram, port);
    std::set<uint16_t> ports;
    for (uint16_t i = 0; i < 5; ++i) {                       // two ports of the guest, in turn
        const std::string word = "datagram " + std::to_string(i);
        const uint16_t own = uint16_t(40000 + i % 2);
        g.udp(own, kGateway, port, bytes(word));
        Address who;
        CHECK(loopback::hear(server, who) == word);
        CHECK(who.is_loopback());
        ports.insert(who.port);
        loopback::say(server, word + " back", &who);
        CHECK(heard(g, from, to) == word + " back");
        CHECK_EQ(from, port);
        CHECK_EQ(to, own);
    }
    CHECK_EQ(ports.size(), size_t(2));
    CHECK(g.silent());
}

TEST_CASE(sizes) {                                           // nothing at all, a whole frame, and more than one
    Guest g;
    uint16_t port = 0, from = 0, to = 0;
    Socket server = loopback::open(Type::Datagram, port);
    Address who;
    for (const size_t size : {size_t(0), size_t(1), size_t(1472)}) {
        g.udp(41000, kGateway, port, bytes(std::string(size, 'n')));
        CHECK(loopback::hear(server, who) == std::string(size, 'n'));
        loopback::say(server, std::string(size, 'm'), &who);
        CHECK(heard(g, from, to) == std::string(size, 'm'));
    }
    std::string large(5000, ' ');
    for (size_t i = 0; i < large.size(); ++i) large[i] = char('A' + i % 57);
    loopback::say(server, large, &who);
    Fragments pieces;
    Frame f;
    Packet p;
    const Packet* whole = nullptr;
    int n = 0;
    while (!whole && g.wait(f) && read(f, p)) {
        whole = pieces.add(p);
        ++n;
    }
    CHECK_EQ(n, 4);
    Datagram d;
    CHECK(whole && look_at(*whole, d) == Look::Good && text(d.data) == large);

    const Bytes all = Guest::datagram(kSelf, 41000, kGateway, port, bytes(large));
    for (size_t at = 0; at < all.size(); at += 1480) {
        const size_t piece = std::min<size_t>(1480, all.size() - at);
        g.frame(0x0800, Guest::packet(kSelf, kGateway, kUdp, View(all).subspan(at, piece), 9, uint32_t(at / 8) | (at + piece < all.size() ? 0x2000 : 0)));
    }
    CHECK(loopback::hear(server, who) == large);
}

// A game that has not said anything is found at the ports that were named for it.
TEST_CASE(found) {
    const uint16_t port = loopback::free_port(Type::Datagram);
    Guest g({}, {port});
    uint16_t own = 0, from = 0, to = 0;
    Socket other = loopback::open(Type::Datagram, own);
    const Address game = Address::ipv4(loopback::kHere, port);
    g.frame(0x0806, bytes("anything"));
    CHECK(g.silent());                                       // it has no address yet
    for (int round = 0; round < 2; ++round) {
        loopback::say(other, "is there a game?", &game);
        g.ip(0xEF010203, kIgmp, View());                     // whatever it sends says who it is
        CHECK(heard(g, from, to) == "is there a game?");
        CHECK_EQ(from, own);
        CHECK_EQ(to, port);
        g.udp(port, kGateway, own, bytes("yes"));
        Address who;
        CHECK(loopback::hear(other, who) == "yes");
        CHECK(who == game);
        g.network.reset();                                   // the console starts again. The port is still its own
    }
}

TEST_CASE(many_ports) {                                      // more than there are sockets for: the oldest go
    Guest g;
    uint16_t port = 0, from = 0, to = 0;
    Socket server = loopback::open(Type::Datagram, port);
    Address first, who;
    g.udp(20000, kGateway, port, bytes("first"));
    loopback::hear(server, first);
    for (uint16_t i = 1; i < 100; ++i) {
        g.clock.advance(1000);
        g.udp(uint16_t(20000 + i), kGateway, port, bytes("x"));
        loopback::hear(server, who);
    }
    loopback::say(server, "to the last", &who);
    CHECK(heard(g, from, to) == "to the last");
    CHECK_EQ(to, 20099u);
}

TEST_MAIN_BEGIN
if (!loopback::there()) return 77;
RUN(echo);
RUN(sizes);
RUN(found);
RUN(many_ports);
TEST_MAIN_END
