// The guest in the host's own network, with Reach::LocalNetwork: it calls everybody, is called, and listens to a group. The other player is a socket of this machine. A
// few small packets go out into the network around, so this runs only where that was asked for: on GitHub's machines (CI), or with NUE_TEST_LOCAL_NETWORK.
//
// Whether a machine hears its own broadcasts depends on its system and its firewall. Two plain sockets try that first, and the whole counts as skipped when a part of it
// had to be left out: "passed" means all of it.
#include "guest.hpp"
#include "loopback.hpp"
#include "nue_test.h"

#include <cstdlib>

using namespace guest;
using loopback::Address;
using loopback::Error;
using loopback::Option;
using loopback::Socket;
using loopback::Type;

namespace {
constexpr uint32_t kGroup = 0xEFFF4E55;                      // 239.255.x.x: of one site
Place place;
int left_out = 0;

Socket player(uint16_t& port, bool in_group = false) {
    Socket s = Socket::open(Type::Datagram, false, Reach::LocalNetwork);
    CHECK(s.set(Option::Broadcast, 1) == Error::None);
    CHECK(s.bind(Address::ipv4(0)) == Error::None);
    s.send_multicast_through(Address::ipv4(place.host));
    if (in_group) s.join(Address::ipv4(kGroup), Address::ipv4(place.host));
    Address a;
    CHECK(s.local(a) == Error::None && a.port);
    port = a.port;
    return s;
}
bool possible(uint32_t address, const char* what) {
    uint16_t port = 0, own = 0;
    Socket a = player(own), b = player(port, true);
    const Address to = Address::ipv4(address, port);
    size_t n = 0;
    const Error e = a.send(bytes("try"), 0, n, &to);
    const bool yes = e == Error::None && loopback::ready(b, loopback::kRead, 1000) & loopback::kRead;
    left_out += !yes;
    std::printf("  %s: %s\n", what, yes ? "this machine hears itself" : "left out, this machine does not hear itself");
    return yes;
}
std::string heard(Guest& g, uint16_t from, uint16_t to) {
    Frame f;
    Packet p;
    Datagram d;
    const bool good = g.wait(f) && read(f, p, d);
    CHECK(good);
    if (!good) return {};
    CHECK_EQ(p.from, place.host);                            // another machine would have its own
    CHECK_EQ(p.to, place.guest);
    CHECK_EQ(d.from, from);
    CHECK_EQ(d.to, to);
    return text(d.data);
}
bool quiet(Guest& g) {                                       // for a while
    for (int i = 0; i < 100; ++i) {
        if (!g.silent()) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return true;
}
}  // namespace

TEST_CASE(everybody) {
    if (!possible(place.broadcast(), "broadcast")) return;
    uint16_t port = 0;
    Socket other = player(port);
    const uint16_t own = loopback::free_port(Type::Datagram);
    Guest g(place);
    g.address = place.guest;
    for (const uint32_t to : {0xFFFFFFFFu, place.guest | ~place.mask}) {
        g.udp(own, to, port, bytes("who plays?"));
        Address who;
        CHECK(loopback::hear(other, who) == "who plays?");
        CHECK_EQ(who.ipv4(), place.host);
        CHECK_EQ(who.port, own);                             // the same number, because the game may tell it to others
        loopback::say(other, "I do", &who);
        CHECK(heard(g, port, own) == "I do");
    }
    g.udp(own, 0xFFFFFFFF, own, bytes("it does not hear itself"));
    CHECK(quiet(g));
}

TEST_CASE(is_called) {                                       // it waits at a port, as whoever opens a game does
    if (!possible(place.broadcast(), "broadcast")) return;
    uint16_t port = 0;
    Socket other = player(port);
    const uint16_t own = loopback::free_port(Type::Datagram);
    Guest g(place, {own});
    g.address = place.guest;
    g.ip(place.gateway, kIgmp, View());
    const Address all = Address::ipv4(place.broadcast(), own);
    loopback::say(other, "who has a game?", &all);
    CHECK(heard(g, port, own) == "who has a game?");
}

TEST_CASE(group) {
    if (!possible(kGroup, "group")) return;
    uint16_t port = 0;
    Socket other = player(port, true);
    const uint16_t own = loopback::free_port(Type::Datagram);
    Guest g(place);
    g.address = place.guest;
    Bytes message = {0x16, 0, 0, 0};
    put32(message, kGroup);
    set16(&message[2], checksum(sum(message)));
    g.udp(own, kGroup, port, bytes("hello"));                // it speaks to it, and is in it only afterwards
    Address who;
    CHECK(loopback::hear(other, who) == "hello");
    CHECK_EQ(who.ipv4(), place.host);
    g.ip(kGroup, kIgmp, message);
    const Address to = Address::ipv4(kGroup, own);
    loopback::say(other, "welcome", &to);
    CHECK(heard(g, port, own) == "welcome");
    message[0] = 0x17;
    set16(&message[2], 0);
    set16(&message[2], checksum(sum(message)));
    g.ip(0xE0000002, kIgmp, message);
    CHECK(g.silent());
}

TEST_MAIN_BEGIN
if (!std::getenv("CI") && !std::getenv("NUE_TEST_LOCAL_NETWORK")) { std::printf("skipped: it sends packets into the local network (NUE_TEST_LOCAL_NETWORK=1 lets it)\n"); return 77; }
place = choose(Reach::LocalNetwork, loopback::interfaces());
if (!place.host || !loopback::reachable(Address::ipv4(place.host), Reach::LocalNetwork)) { std::printf("skipped: this machine is in no local network\n"); return 77; }
RUN(everybody);
RUN(is_called);
RUN(group);
if (left_out && !nue_test::failures()) return 77;
TEST_MAIN_END
