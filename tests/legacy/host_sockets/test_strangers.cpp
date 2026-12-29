// Who may not talk to a socket is not heard by it.
#include "loopback.hpp"

using namespace loopback;

// An address of this machine in its local network can reach the loopback on some systems. For a socket with Reach::Machine such a one is a stranger.
static bool strangers() {
    Address own;
    for (const Interface& i : interfaces()) if (!own.port && i.up && !i.loopback && reachable(i.address, Reach::LocalNetwork)) { own = i.address; own.port = 1; }
    if (!own.port) { std::printf("  skipped: no address in a local network\n"); return false; }
    own.port = 0;
    Socket inside = Socket::open(Type::Datagram, false, Reach::Machine), outside = Socket::open(Type::Datagram, false, Reach::LocalNetwork), friendly = Socket::open(Type::Datagram, false, Reach::Machine);
    Address where;
    CHECK(inside.bind(Address::ipv4(kHere)) == Error::None && inside.local(where) == Error::None);
    size_t n;
    if (outside.bind(own) != Error::None || outside.send(bytes("stranger"), 0, n, &where) != Error::None) {
        std::printf("  skipped: this system lets no other address reach the loopback\n");
        return false;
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
    return true;
}

TEST_MAIN_BEGIN
    if (!loopback::there() || !strangers()) return 77;
TEST_MAIN_END
