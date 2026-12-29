// With the default reach nothing leaves this machine, and the guest is told so in the words of a network.
#include "guest.hpp"
#include "loopback.hpp"
#include "nue_test.h"
#include "usernet/tcp/segment.hpp"

using namespace guest;

namespace {
constexpr uint32_t kFar[] = {0x08080808, 0xC0A80101, 0x0A000009, 0xA9FE0101};    // the Internet, a home, its own network where nobody is, link-local
}  // namespace

TEST_CASE(datagrams) {
    for (const uint32_t to : kFar) {
        Guest g;
        Frame f;
        Packet p;
        g.udp(1000, to, 2000, bytes("hello"));
        CHECK(g.next(f) && read(f, p));
        CHECK_EQ(p.protocol, kIcmp);
        CHECK_EQ(p.from, kGateway);
        CHECK(p.data.size() == 36 && p.data[0] == 3 && p.data[1] == 0);
        CHECK_EQ(get32(&p.data[8 + 16]), to);
        CHECK_EQ(get16(&p.data[28]), 1000u);
        CHECK_EQ(get16(&p.data[30]), 2000u);
        CHECK(g.silent());
    }
}

TEST_CASE(connections) {
    for (const uint32_t to : kFar) {
        Guest g;
        Frame f;
        Packet p;
        Segment s;
        s.from = 1000;
        s.to = 80;
        s.sequence = 5;
        s.flags = kSyn;
        s.window = 8192;
        g.ip(to, kTcp, write(s, kSelf, to));
        CHECK(g.next(f) && read(f, p) && p.protocol == kTcp && look_at(p, s) == Look::Good);
        CHECK_EQ(p.from, to);
        CHECK_EQ(s.flags, kRst | kAck);
        CHECK_EQ(s.acknowledged, 6u);
        CHECK(g.silent());
    }
}

TEST_CASE(everybody) {                                       // nobody answers, and nobody is told that nobody does
    Guest g;
    for (const uint32_t to : {0xFFFFFFFFu, 0x0A0000FFu}) g.udp(1000, to, 2000, bytes("who is there?"));
    CHECK(g.silent());
}

// A group is not everybody: the sockets of this machine say that it is too far, and the guest hears nothing, as with every group without members.
TEST_CASE(groups) {
    Guest g;
    Bytes join = {0x16, 0, 0, 0, 239, 1, 2, 3};
    set16(&join[2], checksum(sum(join)));
    g.ip(0xEF010203, kIgmp, join);
    g.udp(1000, 0xEF010203, 2000, bytes("group"));
    CHECK(g.silent());
}

TEST_MAIN_BEGIN
if (!loopback::there()) return 77;
RUN(datagrams);
RUN(connections);
RUN(everybody);
RUN(groups);
TEST_MAIN_END
