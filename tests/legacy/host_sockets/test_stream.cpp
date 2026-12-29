// Streams between two sockets of this machine.
#include "loopback.hpp"

#include <utility>
#include <vector>

using namespace loopback;

// Both directions at once, in one thread, with pieces of many sizes: nothing is lost, doubled or out of order.
TEST_CASE(both_ways) {
    Pair p;
    CHECK(p.from.is_loopback());
    Address one, other;
    CHECK(p.a.local(one) == Error::None && one == p.from);
    CHECK(p.a.peer(other) == Error::None && other == p.at);
    CHECK(p.b.peer(other) == Error::None && other == one);
    std::string out[2];
    for (size_t i = 0; i < 700001; ++i) { out[0] += char(i * 7 + (i >> 8)); if (i % 3 == 0) out[1] += char(i * 5 + (i >> 9)); }
    std::string in[2];
    size_t sent[2] = {}, piece = 1;
    Socket* const s[2] = {&p.a, &p.b};
    while (in[0].size() < out[1].size() || in[1].size() < out[0].size()) {
        Poll both[2];
        for (int i = 0; i < 2; ++i) both[i] = {s[i], uint32_t(kRead) | (sent[i] < out[i].size() ? uint32_t(kWrite) : 0u), 0};
        if (!poll(both, kLong)) { CHECK(false); break; }
        for (int i = 0; i < 2; ++i) {
            piece = piece * 5 % 40961 + 1;
            size_t n = 0;
            if (both[i].ready & kWrite) {
                const Error e = s[i]->send(bytes(out[i]).subspan(sent[i], std::min(piece, out[i].size() - sent[i])), 0, n);
                CHECK(e == Error::None || e == Error::WouldBlock);
                sent[i] += n;
            }
            if (both[i].ready & kRead) {
                std::vector<uint8_t> room(piece);
                CHECK(s[i]->receive(room, 0, n) == Error::None && n);
                in[i].append(reinterpret_cast<const char*>(room.data()), n);
            }
        }
    }
    CHECK(in[0] == out[1] && in[1] == out[0]);
}

TEST_CASE(half_close) {
    Pair p;
    CHECK(send_all(p.a, "last words") == Error::None);
    CHECK(p.a.shut_down(Side::Send) == Error::None);
    Error e;
    CHECK_TEXT(read(p.b, 100, &e), "last words");    // and then the end
    CHECK(e == Error::None);
    CHECK(send_all(p.b, "still here") == Error::None);      // the other direction goes on
    CHECK_TEXT(read(p.a, 10), "still here");
    size_t n = 7;
    CHECK(p.a.send(bytes("x"), 0, n) == Error::ShutDown && n == 0);
    p.b.close();
    uint8_t room[4];
    CHECK(ready(p.a, kRead) & kRead);
    CHECK(p.a.receive(room, 0, n) == Error::None && n == 0);
    Pair q;
    CHECK(q.a.shut_down(Side::Receive) == Error::None);
    CHECK(q.a.receive(room, 0, n) == Error::None && n == 0);        // nothing more will come: the end, not an error
}

TEST_CASE(sent_and_closed) {
    Pair p;
    CHECK(send_all(p.a, "goodbye") == Error::None);
    p.a.close();
    CHECK(!p.a.is_open());
    Error e;
    CHECK_TEXT(read(p.b, 100, &e), "goodbye");
    CHECK(e == Error::None);
}

TEST_CASE(refusal) {
    const Address closed = nobody();
    Socket s = Socket::open(Type::Stream, false, Reach::Machine);
    const Watch watch;
    Error e = s.connect(closed);
    if (e == Error::InProgress) {
        CHECK((ready(s, kWrite) & (kWrite | kFailed)) == (kWrite | kFailed));
        e = s.take_error();
        CHECK(s.take_error() == Error::None);               // it was asked for
    }
    CHECK(e == Error::ConnectionRefused);
    CHECK(watch() < 1500);                                  // Windows alone tries for two seconds
    // Who does not ask hears of it at the next call.
    Socket t = Socket::open(Type::Stream, false, Reach::Machine);
    e = t.connect(closed);
    size_t n;
    uint8_t room[4];
    if (e == Error::InProgress) { ready(t, kWrite); e = t.receive(room, 0, n); }
    CHECK(e == Error::ConnectionRefused);
    CHECK(t.receive(room, 0, n) == Error::NotConnected);
    CHECK(ready(t, kRead | kWrite, 0) == (kRead | kWrite) && t.take_error() == Error::None);
#if !defined(__APPLE__)                                     // a refused socket is of no more use there
    Socket late = Socket::open(Type::Stream, false, Reach::Machine);
    CHECK(late.bind(closed) == Error::None && late.listen(1) == Error::None);
    e = s.connect(closed);
    CHECK(e == Error::InProgress || e == Error::None);
    CHECK(ready(s, kWrite) == kWrite);
    CHECK(s.take_error() == Error::None);
    CHECK(s.connect(closed) == Error::IsConnected);
#endif
}

TEST_CASE(connecting_again) {                               // how some programs wait for a connection
    Address at;
    Socket listener = listening(at), s = Socket::open(Type::Stream, false, Reach::Machine);
    Error e = s.connect(at);
    for (int i = 0; e != Error::IsConnected && i < 1000; ++i) {
        CHECK(e == Error::InProgress || e == Error::Already || e == Error::None);
        ready(s, kWrite, 10);
        e = s.connect(at);
    }
    CHECK(e == Error::IsConnected);
}

TEST_CASE(reset) {
    Pair p;
    CHECK(p.b.set(Option::Linger, 0) == Error::None);
    p.b.close();
    uint8_t room[4];
    size_t n = 0;
    CHECK(ready(p.a, kRead) & (kRead | kFailed));
    CHECK(p.a.receive(room, 0, n) == Error::ConnectionReset);
    const Error e = p.a.send(bytes("x"), 0, n);
    CHECK(e == Error::ShutDown || e == Error::ConnectionReset || e == Error::ConnectionAborted);     // and no signal ends the program
    Pair q(Option::Linger, 0);                              // whoever asks the socket and not receive()
    q.b.close();
    CHECK(ready(q.a, kRead) & (kRead | kFailed));
    const Error told = q.a.take_error(), again = q.a.take_error();
    CHECK((told == Error::ConnectionReset || told == Error::None) && again == Error::None);
    if (told == Error::None) CHECK(q.a.receive(room, 0, n) == Error::ConnectionReset);              // who has not heard of it there hears of it here
}

TEST_CASE(taken) {
    Address at;
    const Socket listener = listening(at);
    for (const bool reuse : {false, true}) {                // two listeners at one port are never what a console meant
        Socket s = Socket::open(Type::Stream, false, Reach::Machine);
        CHECK(s.set(Option::ReuseAddress, reuse) == Error::None);
        CHECK(s.bind(at) == Error::AddressInUse);
    }
    Socket s = Socket::open(Type::Stream, false, Reach::Machine);
    CHECK(s.bind(Address::ipv4(kHere)) == Error::None);
    CHECK(s.bind(Address::ipv4(kHere)) == Error::Invalid);
}

TEST_CASE(wrong_moments) {
    Socket s = Socket::open(Type::Stream, false, Reach::Machine), out;
    Address a = Address::ipv4(1, 1);
    size_t n;
    uint8_t room[4];
    CHECK(s.local(a) == Error::None && a.is_any() && a.port == 0);
    CHECK(s.peer(a) == Error::NotConnected);
    CHECK(s.send(bytes("x"), 0, n) == Error::NotConnected);
    CHECK(s.receive(room, 0, n) == Error::NotConnected);
    CHECK(s.shut_down(Side::Both) == Error::NotConnected);
    CHECK(s.accept(out, a) == Error::Invalid);
    CHECK_EQ(s.available(), size_t(0));
    CHECK(s.connect(Address::ipv4(kHere)) == Error::AddressNotAvailable);    // port 0
    CHECK(s.listen(1) == Error::None);                      // unbound: at a port of the system's choice, and only for this machine
    CHECK(s.local(a) == Error::None && a.is_loopback() && a.port);
    CHECK(s.accept(out, a) == Error::WouldBlock);
    CHECK(s.connect(Address::ipv4(kHere, 9)) == Error::NotSupported);
    CHECK(s.send(bytes("x"), 0, n) == Error::NotConnected);
    s.close();
    s.close();
    CHECK(s.bind(a) == Error::NotSocket && s.connect(a) == Error::NotSocket && s.listen(1) == Error::NotSocket && s.accept(out, a) == Error::NotSocket);
    CHECK(s.send(bytes("x"), 0, n) == Error::NotSocket && s.receive(room, 0, n) == Error::NotSocket && s.shut_down(Side::Both) == Error::NotSocket);
    CHECK(s.local(a) == Error::NotSocket && s.peer(a) == Error::NotSocket && s.take_error() == Error::NotSocket);
}

TEST_CASE(looking_ahead) {
    Pair p;
    uint8_t room[8];
    size_t n = 0;
    CHECK(p.b.receive(room, 0, n) == Error::WouldBlock && n == 0);
    CHECK(send_all(p.a, "hello") == Error::None);
    for (const Watch watch; p.b.available() < 5 && watch() < kLong;) ready(p.b, kRead, 1);
    CHECK_EQ(p.b.available(), size_t(5));
    CHECK(p.b.receive({room, 3}, kPeek, n) == Error::None && n == 3);
    CHECK_EQ(p.b.available(), size_t(5));
    Address from;
    CHECK(p.b.receive({room, 8}, 0, n, &from) == Error::None && n == 5 && std::memcmp(room, "hello", 5) == 0);
    CHECK(from == p.from);
    CHECK_EQ(p.b.available(), size_t(0));
    CHECK(p.b.receive({}, 0, n) == Error::None && n == 0);
    CHECK(p.a.send({}, 0, n) == Error::None && n == 0);
}

TEST_CASE(urgent) {
    for (const bool in_line : {false, true}) {
        Pair p;
        CHECK(p.b.set(Option::InlineUrgent, in_line) == Error::None);
        size_t n = 0;
        uint8_t byte[1] = {};
        CHECK(send_all(p.a, "abc") == Error::None);
        CHECK(p.a.send(bytes("!"), kUrgentData, n) == Error::None && n == 1);
        if (in_line) {
            CHECK_TEXT(read(p.b, 4), "abc!");
        } else {
            CHECK(ready(p.b, kUrgent) & kUrgent);
            CHECK(p.b.receive(byte, kUrgentData, n) == Error::None && n == 1 && byte[0] == '!');
            CHECK_TEXT(read(p.b, 3), "abc");
        }
    }
}

TEST_CASE(moving) {
    Pair p;
    Socket moved = std::move(p.a);
    CHECK(moved.is_open() && !p.a.is_open());
    CHECK(send_all(moved, "one") == Error::None);
    CHECK_TEXT(read(p.b, 3), "one");
    moved = Socket();                                       // closes the one it had
    CHECK_TEXT(read(p.b, 3), "");
    CHECK(!moved.is_open());
}

TEST_MAIN_BEGIN
    if (!loopback::there()) return 77;
    RUN(both_ways);
    RUN(half_close);
    RUN(sent_and_closed);
    RUN(refusal);
    RUN(connecting_again);
    RUN(reset);
    RUN(taken);
    RUN(wrong_moments);
    RUN(looking_ahead);
    RUN(urgent);
    RUN(moving);
TEST_MAIN_END
