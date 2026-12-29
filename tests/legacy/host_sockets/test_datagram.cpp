// Datagrams between sockets of this machine.
#include "datagram.hpp"

using namespace loopback;

TEST_CASE(there_and_back) {
    Bound a, b;
    CHECK(put(a.s, "question", &b.at) == Error::None);
    Address from;
    CHECK_TEXT(take(b.s, 100, nullptr, &from), "question");
    CHECK(from == a.at);
    CHECK(put(b.s, "answer", &from) == Error::None);
    CHECK_TEXT(take(a.s, 100, nullptr, &from), "answer");
    CHECK(from == b.at);
    size_t n = 0;
    uint8_t room[4];
    CHECK(a.s.receive(room, 0, n) == Error::WouldBlock);
}

TEST_CASE(cut) {
    Bound a, b;
    put(a.s, "0123456789", &b.at);
    put(a.s, "next", &b.at);
    Error e;
    Address from;
    CHECK_TEXT(take(b.s, 4, &e, &from, kPeek), "0123");
    CHECK(e == Error::MessageSize && from == a.at);
    from = {};
    CHECK_TEXT(take(b.s, 4, &e, &from), "0123");
    CHECK(e == Error::MessageSize && from == a.at);
    CHECK_TEXT(take(b.s, 4), "next");                // the rest of the first is gone, and four bytes in room for four are not cut
    put(a.s, "x", &b.at);
    CHECK_TEXT(take(b.s, 0, &e), "");
    CHECK(e == Error::MessageSize);
}

TEST_CASE(empty) {
    Bound a, b;
    CHECK(put(a.s, "", &b.at) == Error::None);
    Address from;
    CHECK_TEXT(take(b.s, 100, nullptr, &from), "");  // a datagram without a byte is one
    CHECK(from == a.at);
}

TEST_CASE(large) {
    Bound a, b;
    std::string big(60000, 'x');
    for (size_t i = 0; i < big.size(); ++i) big[i] = char(i * 3 + (i >> 8));
    CHECK(put(a.s, big, &b.at) == Error::None);
    CHECK(take(b.s, 65536) == big);
    CHECK(put(a.s, std::string(70000, 'x'), &b.at) == Error::MessageSize);
}

TEST_CASE(waiting) {
    Bound a, b;
    CHECK_EQ(b.s.available(), size_t(0));
    put(a.s, "one", &b.at);
    put(a.s, "seven..", &b.at);
    CHECK(ready(b.s, kRead) & kRead);
    CHECK_EQ(b.s.available(), size_t(3));                   // what the next receive() gives, not the sum
    take(b.s);
    CHECK(ready(b.s, kRead) & kRead);
    CHECK_EQ(b.s.available(), size_t(7));
}

TEST_CASE(one_other_side) {
    Bound a, b, stranger;
    CHECK(put(a.s, "x") == Error::AddressRequired);
    CHECK(a.s.connect(b.at) == Error::None);
    Address peer;
    CHECK(a.s.peer(peer) == Error::None && peer == b.at);
    CHECK(put(a.s, "to b") == Error::None);
    CHECK_TEXT(take(b.s), "to b");
    put(stranger.s, "not for you", &a.at);
    put(b.s, "from b", &a.at);
    CHECK_TEXT(take(a.s), "from b");
    CHECK(a.s.connect(stranger.at) == Error::None);         // datagram sockets may change their mind
    CHECK(put(a.s, "hello") == Error::None);
    CHECK_TEXT(take(stranger.s), "hello");
}

TEST_CASE(nobody_there) {
    Address closed;
    { Bound gone; closed = gone.at; }
    // Connected: the next call says that nobody has the port.
    Bound a;
    CHECK(a.s.connect(closed) == Error::None);
    put(a.s, "x");
    CHECK(ready(a.s, kRead) & (kRead | kFailed));
    size_t n;
    uint8_t room[8];
    CHECK(a.s.receive(room, 0, n) == Error::ConnectionRefused);
    // Not connected: a socket with many partners goes on as if nothing had happened.
    Bound b, c;
    put(b.s, "x", &closed);
    CHECK(put(c.s, "hello", &b.at) == Error::None);
    CHECK_TEXT(take(b.s), "hello");
    CHECK(b.s.take_error() == Error::None);
}

TEST_CASE(odd_addresses) {
    Bound a, b;
    Address no_port = b.at, any = Address::ipv4(0, b.at.port), six = b.at, mapped;
    no_port.port = 0;
    CHECK(put(a.s, "x", &no_port) == Error::AddressNotAvailable);
    CHECK(put(a.s, "any", &any) == Error::None);            // is this machine
    CHECK_TEXT(take(b.s), "any");
    parse("::1", six);
    six.port = b.at.port;
    CHECK(put(a.s, "x", &six) == Error::FamilyNotSupported);
    parse("::ffff:127.0.0.1", mapped);
    mapped.port = b.at.port;
    CHECK(put(a.s, "mapped", &mapped) == Error::None);
    CHECK_TEXT(take(b.s), "mapped");
    CHECK(a.s.listen(1) == Error::NotSupported);
    Socket out;
    CHECK(a.s.accept(out, any) == Error::NotSupported);
    CHECK(put(a.s, "still fine", &b.at) == Error::None);
    CHECK_TEXT(take(b.s), "still fine");
}

TEST_MAIN_BEGIN
    if (!loopback::there()) return 77;
    RUN(there_and_back);
    RUN(cut);
    RUN(empty);
    RUN(large);
    RUN(waiting);
    RUN(one_other_side);
    RUN(nobody_there);
    RUN(odd_addresses);
TEST_MAIN_END
