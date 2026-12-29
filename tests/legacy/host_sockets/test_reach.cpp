// How far a guest gets: with Reach::Machine nothing listens outside, nothing leaves, and nobody from outside is heard. No test here sends a packet beyond this machine.
#include "loopback.hpp"

using namespace loopback;

static const char* const kFar[] = {"8.8.8.8", "11.0.0.1"};                                          // further than the local network
static const char* const kNear[] = {"192.168.1.1", "10.0.0.1", "169.254.1.1", "224.0.0.251", "239.1.2.3", "255.255.255.255"};
static Address at(const char* text, uint16_t port = 80) { Address a; CHECK(parse(text, a)); a.port = port; return a; }

static void does_not_leave(const Address& to, Reach reach) {
    const auto untouched = [](const Socket& s) { Address a; return s.local(a) == Error::None && a.port == 0; };       // the system never heard of it
    Socket stream = Socket::open(Type::Stream, to.v6, reach), datagram = Socket::open(Type::Datagram, to.v6, reach);
    CHECK(stream.is_open() && datagram.is_open());
    CHECK(stream.connect(to) == Error::NetworkUnreachable && untouched(stream));
    CHECK(datagram.set(Option::Broadcast, 1) == Error::None);
    size_t n = 9;
    CHECK(datagram.send(bytes("x"), 0, n, &to) == Error::NetworkUnreachable && n == 0 && untouched(datagram));
    CHECK(datagram.connect(to) == Error::NetworkUnreachable && untouched(datagram));
    CHECK(datagram.send(bytes("x"), 0, n) == Error::AddressRequired);
}

TEST_CASE(limits) {
    for (const char* a : kFar) { does_not_leave(at(a), Reach::Machine); does_not_leave(at(a), Reach::LocalNetwork); }
    for (const char* a : kNear) does_not_leave(at(a), Reach::Machine);
    if (!there_v6()) return;
    for (const char* a : {"2001:db8::1", "::ffff:8.8.8.8"}) { does_not_leave(at(a), Reach::Machine); does_not_leave(at(a), Reach::LocalNetwork); }
    for (const char* a : {"fe80::1", "fd00::1", "ff02::1", "::ffff:192.168.1.1"}) does_not_leave(at(a), Reach::Machine);
}

TEST_CASE(listening_inside) {
    for (const Type type : {Type::Stream, Type::Datagram}) {
        for (const char* a : {"0.0.0.0", "224.0.0.251", "255.255.255.255"}) {                       // what programs bind to that look for others
            Socket s = Socket::open(type, false, Reach::Machine);
            CHECK(s.bind(at(a, 0)) == Error::None);
            Address own;
            CHECK(s.local(own) == Error::None && own.ipv4() == kHere && own.port);
        }
        Socket s = Socket::open(type, false, Reach::Machine);
        CHECK(s.bind(at("192.168.1.2", 0)) == Error::AddressNotAvailable);
        for (const Interface& i : interfaces()) if (!i.loopback) CHECK(s.bind(i.address) == Error::AddressNotAvailable);
        CHECK(s.bind(at("127.0.0.1", 0)) == Error::None);
    }
    if (there_v6()) {
        Socket s = Socket::open(Type::Stream, true, Reach::Machine);
        Address own;
        CHECK(s.bind(at("::", 0)) == Error::None && s.local(own) == Error::None);
        CHECK_STR(text(own).c_str(), "::1");
    }
    // A socket that only sends has a port as well, and that one is not open to others either.
    Socket to = Socket::open(Type::Datagram, false, Reach::Machine), s = Socket::open(Type::Datagram, false, Reach::Machine);
    Address there, own;
    CHECK(to.bind(at("0.0.0.0", 0)) == Error::None && to.local(there) == Error::None);
    size_t n;
    CHECK(s.send(bytes("x"), 0, n, &there) == Error::None);
    CHECK(s.local(own) == Error::None && own.ipv4() == kHere && own.port);
}

TEST_CASE(any_is_here) {                                    // connecting to 0.0.0.0, which Windows does not know
    Address where, from;
    Socket listener = listening(where), s = Socket::open(Type::Stream, false, Reach::Machine);
    const Error e = s.connect(Address::ipv4(0, where.port));
    CHECK(e == Error::InProgress || e == Error::None);
    CHECK(accepted(listener, from).is_open());
}

// An address of this machine in its local network can reach the loopback on some systems. For a socket with Reach::Machine such a one is a stranger.
TEST_CASE(strangers) {
    Address own;
    for (const Interface& i : interfaces()) if (!own.port && i.up && !i.loopback && reachable(i.address, Reach::LocalNetwork)) { own = i.address; own.port = 1; }
    if (!own.port) { std::printf("  no address in a local network: left out\n"); return; }
    own.port = 0;
    Socket inside = Socket::open(Type::Datagram, false, Reach::Machine), outside = Socket::open(Type::Datagram, false, Reach::LocalNetwork), friendly = Socket::open(Type::Datagram, false, Reach::Machine);
    Address where;
    CHECK(inside.bind(Address::ipv4(kHere)) == Error::None && inside.local(where) == Error::None);
    size_t n;
    if (outside.bind(own) != Error::None || outside.send(bytes("stranger"), 0, n, &where) != Error::None) {
        std::printf("  this system lets no other address reach the loopback: left out\n");
        return;
    }
    CHECK(outside.send(bytes("again"), 0, n, &where) == Error::None);
    CHECK(friendly.send(bytes("friend"), 0, n, &where) == Error::None);
    ready(inside, kRead);
    CHECK_EQ(inside.available(), size_t(6));
    CHECK(outside.send(bytes("late"), 0, n, &where) == Error::None);
    uint8_t room[16];
    Address from;
    CHECK(inside.receive(room, kPeek, n, &from) == Error::None && n == 6 && from.is_loopback());
    CHECK(inside.receive(room, 0, n, &from) == Error::None && n == 6 && std::memcmp(room, "friend", 6) == 0);
    CHECK(inside.receive(room, 0, n, &from) == Error::WouldBlock);
    // The same for a connection.
    Socket listener = listening(where), stranger = Socket::open(Type::Stream, false, Reach::LocalNetwork), out;
    CHECK(stranger.bind(own) == Error::None);
    const Error e = stranger.connect(where);
    CHECK(e == Error::InProgress || e == Error::None);
    CHECK(ready(listener, kRead) & kRead);
    CHECK(listener.accept(out, from) == Error::WouldBlock && !out.is_open());
    CHECK(ready(stranger, kRead) & (kRead | kFailed));      // whom it closes the door on
    std::printf("  strangers from %s were not heard\n", text(own).c_str());
}

TEST_CASE(groups) {
    const Address group = at("239.255.77.77", 0), any = at("0.0.0.0", 0), here = at("127.0.0.1", 0);
    Socket alone = Socket::open(Type::Datagram, false, Reach::Machine), stream = Socket::open(Type::Stream, false, Reach::Machine);
    CHECK(alone.join(group, any) == Error::None && alone.send_multicast_through(any) == Error::None && alone.leave(group, any) == Error::None);
    CHECK(alone.join(here, any) == Error::Invalid);         // no group
    CHECK(alone.join(at("ff02::1"), any) == Error::FamilyNotSupported);
    CHECK(stream.join(group, any) == Error::NotSupported && stream.send_multicast_through(any) == Error::NotSupported);
    CHECK(Socket().join(group, any) == Error::NotSocket);

    // A real group, but only on the loopback interface, and with a life of no hop at all.
    Socket in = Socket::open(Type::Datagram, false, Reach::LocalNetwork), out = Socket::open(Type::Datagram, false, Reach::LocalNetwork);
#if defined(_WIN32)
    CHECK(in.bind(here) == Error::None);                    // Windows takes what comes to this interface, the others what is for this address
#else
    CHECK(in.bind(group) == Error::None);
#endif
    CHECK(in.join(group, here) == Error::None);
    CHECK(in.join(group, here) != Error::None);             // twice
    CHECK(out.bind(here) == Error::None && out.send_multicast_through(here) == Error::None);
    CHECK(out.set(Option::MulticastTimeToLive, 0) == Error::None && out.set(Option::MulticastLoop, 1) == Error::None);
    Address to;
    in.local(to);
    const uint16_t port = to.port;
    to = group;
    to.port = port;
    size_t n;
    uint8_t room[16];
    Address from;
    CHECK(out.send(bytes("all"), 0, n, &to) == Error::None);
    CHECK(ready(in, kRead) & kRead);
    CHECK(in.receive(room, 0, n, &from) == Error::None && n == 3 && std::memcmp(room, "all", 3) == 0 && from.is_loopback());
    CHECK(in.leave(group, here) == Error::None);
    CHECK(out.send(bytes("nobody"), 0, n, &to) == Error::None);
    CHECK_EQ(ready(in, kRead, 100), 0u);
}

TEST_MAIN_BEGIN
    if (!loopback::there()) return 77;
    RUN(limits);
    RUN(listening_inside);
    RUN(any_is_here);
    RUN(strangers);
    RUN(groups);
TEST_MAIN_END
