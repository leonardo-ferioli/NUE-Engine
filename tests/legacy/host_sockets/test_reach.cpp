// How far a guest gets: with Reach::Machine nothing listens outside and nothing leaves. No test here sends a packet beyond this machine.
#include "reach.hpp"

using namespace loopback;

static const char* const kFar[] = {"8.8.8.8", "11.0.0.1"};                                          // further than the local network
static const char* const kNear[] = {"192.168.1.1", "10.0.0.1", "169.254.1.1", "224.0.0.251", "239.1.2.3", "255.255.255.255"};

TEST_CASE(limits) {
    for (const char* a : kFar) { does_not_leave(at(a), Reach::Machine); does_not_leave(at(a), Reach::LocalNetwork); }
    for (const char* a : kNear) does_not_leave(at(a), Reach::Machine);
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
    RUN(groups);
TEST_MAIN_END
