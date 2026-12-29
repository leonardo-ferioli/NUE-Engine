// IPv6: over ::1, and what a socket of both families says to IPv4.
#include "datagram.hpp"
#include "reach.hpp"
#include "talk.hpp"

using namespace loopback;

TEST_CASE(both_families) {
    Bound a(true), b(true), four;
    CHECK(put(a.s, "six", &b.at) == Error::None);
    Address from;
    CHECK_TEXT(take(b.s, 100, nullptr, &from), "six");
    CHECK(from == a.at && text(from) == "::1");
    // A socket of IPv6 that is not bound to ::1 speaks to IPv4 as well.
    Socket s = Socket::open(Type::Datagram, true, Reach::Machine);
    CHECK(put(s, "six to four", &four.at) == Error::None);
    CHECK_TEXT(take(four.s, 100, nullptr, &from), "six to four");
    CHECK(text(from) == "127.0.0.1");
    CHECK(put(four.s, "back", &from) == Error::None);
    CHECK_TEXT(take(s, 100, nullptr, &from), "back");
    CHECK(text(from) == "::ffff:127.0.0.1" && from.port == four.at.port);
    Address at, who;
    Socket listener = listening(at), t = Socket::open(Type::Stream, true, Reach::Machine);
    const Error e = t.connect(at);
    CHECK(e == Error::InProgress || e == Error::None);
    Socket side = accepted(listener, who);
    CHECK(send_all(side, "stream") == Error::None);
    CHECK_TEXT(read(t, 6), "stream");
}

TEST_CASE(limits) {
    for (const char* a : {"2001:db8::1", "::ffff:8.8.8.8"}) { does_not_leave(at(a), Reach::Machine); does_not_leave(at(a), Reach::LocalNetwork); }
    for (const char* a : {"fe80::1", "fd00::1", "ff02::1", "::ffff:192.168.1.1"}) does_not_leave(at(a), Reach::Machine);
    Socket s = Socket::open(Type::Stream, true, Reach::Machine);
    Address own;
    CHECK(s.bind(at("::", 0)) == Error::None && s.local(own) == Error::None);
    CHECK_TEXT(text(own), "::1");
}

TEST_CASE(second_address) {                                 // "localhost" is 127.0.0.1 and ::1, and this server listens at the second
    Address at, from;
    Socket listener = listening(at, Reach::Machine, true), side;
    HttpRequest r;
    CHECK(parse("http://localhost:" + std::to_string(at.port) + "/", r.url));
    auto x = HttpExchange::start(r, Reach::Machine);
    for (const Watch w; !side.is_open() && w() < kLong;) { x->pump(1); listener.accept(side, from); }
    CHECK(side.is_open() && text(from) == "::1");
    CHECK(send_all(side, "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n") == Error::None);
    for (const Watch w; x->pump(20) < State::Done && w() < kLong;) {}
    CHECK(x->pump() == State::Done && x->status() == 200);
}

TEST_MAIN_BEGIN
    if (!loopback::there() || !loopback::there_v6()) return 77;
    RUN(both_families);
    RUN(limits);
    RUN(second_address);
TEST_MAIN_END
