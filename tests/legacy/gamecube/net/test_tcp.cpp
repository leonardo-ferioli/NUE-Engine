// The guest's TCP connections against sockets of this machine: how they begin, carry bytes and end.
#include "loopback.hpp"
#include "nue_test.h"
#include "tcp_guest.hpp"

using namespace guest;
using loopback::Address;
using loopback::Error;
using loopback::kRead;
using loopback::Socket;
using loopback::Type;

namespace {
Socket accepted(Socket& listener) {
    Socket s;
    Address from;
    Error e = Error::WouldBlock;
    while (e == Error::WouldBlock && loopback::ready(listener, kRead)) e = listener.accept(s, from);
    CHECK(e == Error::None && s.is_open());
    return s;
}
// Up to `bytes` from the host's side while the network goes on; `end` says how it ended, if it did.
std::string take(Guest& g, Socket& s, size_t bytes, Error* end = nullptr, bool* closed = nullptr) {
    std::string got;
    const auto last = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (got.size() < bytes && std::chrono::steady_clock::now() < last) {
        uint8_t room[4096];
        size_t n = 0;
        const Error e = s.receive({room, std::min(sizeof room, bytes - got.size())}, 0, n);
        if (e == Error::WouldBlock) {
            g.network.pump();
            loopback::ready(s, kRead, 5);
            continue;
        }
        if (end) *end = e;
        if (closed) *closed = e == Error::None && !n;
        if (e != Error::None || !n) break;
        got.append(reinterpret_cast<const char*>(room), n);
    }
    return got;
}
bool closed(Guest& g, Socket& s) {
    bool yes = false;
    return take(g, s, 1, nullptr, &yes).empty() && yes;
}
std::string pattern(size_t n) {
    std::string s(n, ' ');
    for (size_t i = 0; i < n; ++i) s[i] = char(' ' + (i * 31 + i / 95) % 95);
    return s;
}
}  // namespace

TEST_CASE(both_ways) {
    Guest g;
    uint16_t port = 0;
    Socket listener = loopback::open(Type::Stream, port);
    TcpGuest t(g, 3000, port);
    CHECK(t.connect());
    Socket server = accepted(listener);
    t.send(kAck | kPsh, bytes("GET / "));
    CHECK(t.hear() && t.last.flags == kAck && t.last.acknowledged == t.next);    // heard at once
    t.send(kAck | kPsh, bytes("please"));
    CHECK(take(g, server, 12) == "GET / please");
    loopback::say(server, "here it is");
    CHECK(t.read_bytes(10) == "here it is");

    // The guest closes first; the server still has something to say.
    t.send(kFin | kAck);
    CHECK(closed(g, server));
    loopback::say(server, "bye");
    CHECK(t.read_bytes(3) == "bye");
    server.close();
    CHECK(t.end());
    CHECK(g.silent());
    t.raw(kFin | kAck, t.next - 1);                          // it did not hear that its end was heard
    CHECK(t.hear() && t.last.flags == kAck && t.last.acknowledged == t.next);
    g.clock.advance(g.clock.microseconds(3000000));          // then nobody remembers
    g.network.pump();
    t.send(kAck, bytes("?"));
    CHECK(t.hear() && t.last.flags & kRst);
}

TEST_CASE(server_closes_first) {
    Guest g;
    uint16_t port = 0;
    Socket listener = loopback::open(Type::Stream, port);
    TcpGuest t(g, 3001, port);
    CHECK(t.connect());
    Socket server = accepted(listener);
    loopback::say(server, "all");
    CHECK(server.shut_down(loopback::Side::Send) == Error::None);
    CHECK(t.read_bytes(3) == "all");
    CHECK(t.end());
    t.send(kAck | kPsh, bytes("I am not finished"));         // half of it is open
    CHECK(take(g, server, 17) == "I am not finished");
    t.send(kFin | kAck);
    CHECK(closed(g, server));
}

TEST_CASE(refused) {
    Guest g;
    TcpGuest t(g, 3002, loopback::free_port(Type::Stream));
    t.send(kSyn);
    CHECK(t.wait());
    CHECK_EQ(t.last.flags, kRst | kAck);
    CHECK_EQ(t.last.acknowledged, t.next);
    t.send(kAck);                                            // of nothing
    CHECK(t.hear() && t.last.flags == kRst);
    t.send(kRst);                                            // a reset is not answered
    CHECK(g.silent());
}

TEST_CASE(resets) {
    Guest g;
    uint16_t port = 0;
    Socket listener = loopback::open(Type::Stream, port);
    {
        TcpGuest t(g, 3003, port);
        CHECK(t.connect());
        Socket server = accepted(listener);
        t.send(kRst | kAck);
        Error e = Error::None;
        CHECK(take(g, server, 1, &e).empty());
        CHECK(e == Error::ConnectionReset);
    }
    TcpGuest t(g, 3004, port);
    CHECK(t.connect());
    Socket server = accepted(listener);
    server.set(loopback::Option::Linger, 0);
    server.close();
    CHECK(t.wait_for(kRst) && t.last.flags & kRst);
    CHECK(g.silent());

    // The console starts anew: whoever it spoke with hears of it.
    TcpGuest u(g, 3005, port);
    CHECK(u.connect());
    server = accepted(listener);
    g.network.reset();
    Error e = Error::None;
    CHECK(take(g, server, 1, &e).empty());
    CHECK(e == Error::ConnectionReset);
}

TEST_CASE(much_to_the_guest) {
    Guest g;
    uint16_t port = 0;
    Socket listener = loopback::open(Type::Stream, port);
    TcpGuest t(g, 3006, port);
    t.longest = 700;
    t.window = 5000;
    CHECK(t.connect());
    Socket server = accepted(listener);
    const std::string all = pattern(300000);
    std::string got;
    size_t given = 0;
    while (got.size() < all.size()) {
        size_t n = 0;
        if (given < all.size() && server.send(bytes(std::string_view(all).substr(given)), 0, n) == Error::None) given += n;
        const std::string part = t.read_bytes(1);
        if (part.empty()) break;
        got += part;
    }
    CHECK_EQ(got.size(), all.size());
    CHECK(got == all);
}

TEST_CASE(much_from_the_guest) {
    Guest g;
    uint16_t port = 0;
    Socket listener = loopback::open(Type::Stream, port);
    TcpGuest t(g, 3007, port);
    CHECK(t.connect());
    Socket server = accepted(listener);
    const std::string all = pattern(300000);
    std::string got;
    uint32_t room = t.last.window;
    size_t given = 0;
    const uint32_t start = t.next;
    for (int idle = 0; got.size() < all.size() && idle < 1000; ++idle) {
        while (given < all.size() && room >= 1000) {         // as much as it is allowed
            const size_t n = std::min<size_t>(1000, all.size() - given);
            t.send(kAck, bytes(std::string_view(all).substr(given, n)));
            given += n;
            while (t.hear()) room = t.last.window - (t.next - t.last.acknowledged);
        }
        const std::string part = take(g, server, 3000);
        if (!part.empty()) idle = 0;
        got += part;
        g.network.pump();
        while (t.hear()) room = t.last.window - (t.next - t.last.acknowledged);
    }
    CHECK_EQ(t.next - start, uint32_t(all.size()));
    CHECK_EQ(got.size(), all.size());
    CHECK(got == all);
}

// The driver of a console drops what it has no room for. What was not acknowledged comes once more, and what comes twice from the guest counts once.
TEST_CASE(lost) {
    Guest g;
    uint16_t port = 0;
    Socket listener = loopback::open(Type::Stream, port);
    TcpGuest t(g, 3008, port);
    t.send(kSyn);
    CHECK(t.wait() && t.last.flags == (kSyn | kAck));
    const uint32_t first = t.last.sequence;
    g.clock.advance(g.clock.microseconds(1100000));
    CHECK(t.wait() && t.last.flags == (kSyn | kAck) && t.last.sequence == first);
    t.raw(kSyn, t.next - 1);                                 // or it asks again itself
    CHECK(t.hear() && t.last.flags == (kSyn | kAck) && t.last.sequence == first);
    t.expected = first + 1;
    t.send(kAck);
    Socket server = accepted(listener);

    loopback::say(server, "one");
    CHECK(t.wait() && text(t.last.data) == "one");
    loopback::say(server, "two");
    CHECK(t.wait() && text(t.last.data) == "two");
    CHECK(g.silent());
    g.clock.advance(g.clock.microseconds(1100000));
    CHECK(t.wait() && text(t.last.data) == "onetwo" && t.last.sequence == t.expected);
    g.clock.advance(g.clock.microseconds(1100000));
    CHECK(g.silent());                                       // it is patient, the second time twice as much
    g.clock.advance(g.clock.microseconds(1100000));
    CHECK(t.wait() && text(t.last.data) == "onetwo");
    t.expected += 6;
    t.send(kAck);

    t.send(kAck, bytes("abc"));
    CHECK(t.hear());
    t.raw(kAck, t.next - 3, bytes("abcdef"));                // its answer was lost, and it has more now
    t.next += 3;
    CHECK(t.hear() && t.last.acknowledged == t.next);
    t.raw(kAck, t.next + 3, bytes("jkl"));                   // something is missing before this
    CHECK(t.hear() && t.last.acknowledged == t.next);
    t.send(kAck, bytes("ghijkl"));
    CHECK(t.hear() && t.last.acknowledged == t.next);
    CHECK(take(g, server, 12) == "abcdefghijkl");
    t.raw(kAck, t.next - 1);                                 // "are you still there?"
    CHECK(t.hear() && t.last.flags == kAck && t.last.acknowledged == t.next);
    t.raw(kAck, t.next);
    CHECK(!g.next(t.frame));                                 // nothing to say to that

    loopback::say(server, "never heard");                    // a guest that is gone
    int said = 0;
    for (int i = 0; i < 20; ++i) {
        if (t.wait_for(kRst) && t.last.flags & kRst) break;
        ++said;
        g.clock.advance(g.clock.microseconds(33000000));
    }
    CHECK_EQ(said, 9);
    Error e = Error::None;
    CHECK(take(g, server, 1, &e).empty());
    CHECK(e == Error::ConnectionReset);
}

TEST_CASE(no_room) {                                         // the guest's window closes, and opens without its saying so
    Guest g;
    uint16_t port = 0;
    Socket listener = loopback::open(Type::Stream, port);
    TcpGuest t(g, 3009, port);
    t.window = 4;
    CHECK(t.connect());
    Socket server = accepted(listener);
    loopback::say(server, "0123456789");
    CHECK(t.wait() && text(t.last.data) == "0123");
    t.expected += 4;
    t.window = 0;
    t.send(kAck);
    CHECK(g.silent());
    g.clock.advance(g.clock.microseconds(1100000));
    CHECK(t.wait() && text(t.last.data) == "4");             // one byte, to hear how things are
    t.send(kAck);                                            // not better
    CHECK(g.silent());
    g.clock.advance(g.clock.microseconds(1100000));
    CHECK(t.wait() && text(t.last.data) == "4");
    ++t.expected;
    t.window = 1000;
    t.send(kAck);
    CHECK(t.wait() && text(t.last.data) == "56789");
}

TEST_CASE(same_ports_again) {                                // the game was started anew without a word
    Guest g;
    uint16_t port = 0;
    Socket listener = loopback::open(Type::Stream, port);
    TcpGuest old(g, 3010, port);
    CHECK(old.connect());
    Socket first = accepted(listener);
    TcpGuest t(g, 3010, port);
    t.next = 5;
    CHECK(t.connect());
    Socket second = accepted(listener);
    Error e = Error::None;
    CHECK(take(g, first, 1, &e).empty() && e == Error::ConnectionReset);
    t.send(kAck, bytes("new"));
    CHECK(take(g, second, 3) == "new");
}

// Somebody connects to the game: a port that was named for it.
TEST_CASE(server_in_the_guest) {
    const uint16_t port = loopback::free_port(Type::Stream);
    Guest g({}, {}, {port});
    g.ip(kGateway, kUdp, Guest::datagram(kSelf, 1, kGateway, 2, bytes("hello")));                    // whatever it sends says who it is
    Socket client = Socket::open(Type::Stream, false, loopback::Reach::Machine);
    const Error c = client.connect(Address::ipv4(loopback::kHere, port));
    CHECK(c == Error::None || c == Error::InProgress);
    CHECK(loopback::ready(client, loopback::kWrite) & loopback::kWrite);
    CHECK(client.take_error() == Error::None);
    Address own;
    client.local(own);

    TcpGuest t(g, port, own.port);
    CHECK(t.wait() && t.last.flags == kSyn);
    CHECK_EQ(t.last.longest, 1460u);
    t.expected = t.last.sequence + 1;
    t.send(kSyn | kAck);
    CHECK(t.hear() && t.last.flags == kAck && t.last.acknowledged == t.next);
    loopback::say(client, "question");
    CHECK(t.read_bytes(8) == "question");
    t.send(kAck | kPsh, bytes("answer"));
    CHECK(take(g, client, 6) == "answer");
    t.send(kFin | kAck);
    CHECK(closed(g, client));
    client.close();
    CHECK(t.end());

    Socket second = Socket::open(Type::Stream, false, loopback::Reach::Machine);
    second.connect(Address::ipv4(loopback::kHere, port));
    CHECK(loopback::ready(second, loopback::kWrite) & loopback::kWrite);
    second.local(own);
    TcpGuest u(g, port, own.port);
    CHECK(u.wait() && u.last.flags == kSyn);
    u.expected = u.last.sequence + 1;
    u.send(kRst | kAck);                                     // the game does not listen
    Error e = Error::None;
    CHECK(take(g, second, 1, &e).empty() && e == Error::ConnectionReset);
}

TEST_MAIN_BEGIN
if (!loopback::there()) return 77;
RUN(both_ways);
RUN(server_closes_first);
RUN(refused);
RUN(resets);
RUN(much_to_the_guest);
RUN(much_from_the_guest);
RUN(lost);
RUN(no_room);
RUN(same_ports_again);
RUN(server_in_the_guest);
TEST_MAIN_END
