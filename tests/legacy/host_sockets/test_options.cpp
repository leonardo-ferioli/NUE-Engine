// Options written and read back, the ones that do not exist for a kind of socket, and closing with something unsent.
#include "loopback.hpp"

#include <vector>

using namespace loopback;

static int32_t value(const Socket& s, Option o) { int32_t v = -99; CHECK(s.get(o, v) == Error::None); return v; }
static void there_and_back(Socket& s, Option o, std::initializer_list<int32_t> values) {
    for (const int32_t v : values) {
        const Error e = s.set(o, v);
        if (e != Error::None || value(s, o) != v) { CHECK(false); std::printf("  option %u, value %d: %s\n", unsigned(o), v, name(e)); }
    }
}

TEST_CASE(read_back) {
    const bool six = there_v6();
    for (const Type type : {Type::Stream, Type::Datagram}) for (const bool v6 : {false, true}) {
        if (v6 && !six) continue;
        Socket s = Socket::open(type, v6, Reach::Machine);
        CHECK(s.is_open() && s.type() == type);
        for (const Option o : {Option::ReuseAddress, Option::ReusePort, Option::Broadcast, Option::KeepAlive, Option::InlineUrgent}) {
            CHECK_EQ(value(s, o), 0);
            there_and_back(s, o, {1, 0});
            CHECK(s.set(o, 256) == Error::None);            // any number but 0 is a yes
            CHECK_EQ(value(s, o), 1);
            CHECK(s.set(o, 0) == Error::None);
        }
        CHECK_EQ(value(s, Option::Linger), -1);
        there_and_back(s, Option::Linger, {0, 5, -1});
        there_and_back(s, Option::SendBuffer, {16384, 65536});
        there_and_back(s, Option::ReceiveBuffer, {16384, 65536});
        there_and_back(s, Option::TimeToLive, {1, 64, 255});
        there_and_back(s, Option::TypeOfService, {0x10, 0});
        for (const Option o : {Option::SendBuffer, Option::ReceiveBuffer}) CHECK(s.set(o, 0) == Error::Invalid);
        for (const Option o : {Option::TimeToLive, Option::TypeOfService}) CHECK(s.set(o, 256) == Error::Invalid && s.set(o, -1) == Error::Invalid);
        CHECK(s.set(Option::Linger, -2) == Error::Invalid);
        int32_t v = 0;
        if (type == Type::Stream) {
            CHECK_EQ(value(s, Option::NoDelay), 0);
            there_and_back(s, Option::NoDelay, {1, 0});
            CHECK(s.set(Option::MulticastTimeToLive, 1) == Error::OptionNotSupported && s.get(Option::MulticastLoop, v) == Error::OptionNotSupported);
        } else {
            CHECK_EQ(value(s, Option::MulticastTimeToLive), 1);
            there_and_back(s, Option::MulticastTimeToLive, {0, 32, 1});
            CHECK_EQ(value(s, Option::MulticastLoop), 1);
            there_and_back(s, Option::MulticastLoop, {0, 1});
            CHECK(s.set(Option::NoDelay, 1) == Error::OptionNotSupported && s.get(Option::NoDelay, v) == Error::OptionNotSupported);
        }
    }
    Socket none;
    int32_t v = 0;
    CHECK(none.set(Option::KeepAlive, 1) == Error::NotSocket && none.get(Option::KeepAlive, v) == Error::NotSocket);
}

TEST_CASE(inherited) {                                      // what a listener has, its connections have
    Pair p(Option::KeepAlive, 1);
    CHECK_EQ(value(p.b, Option::KeepAlive), 1);
    CHECK_EQ(value(p.a, Option::KeepAlive), 0);
    Pair q(Option::Linger, 0);
    CHECK_EQ(value(q.b, Option::Linger), 0);
    q.b.close();
    uint8_t room[1];
    size_t n;
    ready(q.a, kRead);
    CHECK(q.a.receive(room, 0, n) == Error::ConnectionReset);
}

TEST_CASE(closing_does_not_wait) {
    Pair p;
    CHECK(p.a.set(Option::Linger, 5) == Error::None);
    const std::string much(1 << 20, 'x');
    size_t sent = 0;
    for (int i = 0; i < 64; ++i) {                          // more than the other side has room for
        size_t n = 0;
        if (p.a.send(bytes(much), 0, n) != Error::None) break;
        sent += n;
    }
    const Watch watch;
    p.a.close();
    CHECK(watch() < 2000);
    Error e;
    CHECK_EQ(read(p.b, sent + 1, &e).size(), sent);         // and everything arrives
    CHECK(e == Error::None);
}

TEST_CASE(reused_port) {                                    // a server that starts again while its old connections die
    Address at;
    {
        Pair p(Option::ReuseAddress, 1);                    // it always says so: Linux asks the old connections as well
        at = p.at;
        p.b.close();                                        // the server's side ends first: its port waits
        uint8_t room[1];
        size_t n;
        ready(p.a, kRead);
        CHECK(p.a.receive(room, 0, n) == Error::None);
    }
    Socket s = Socket::open(Type::Stream, false, Reach::Machine);
    CHECK(s.set(Option::ReuseAddress, 1) == Error::None);
    const Error e = s.bind(at);
    if (e != Error::None) std::printf("  bind: %s\n", name(e));
    CHECK(e == Error::None && s.listen(1) == Error::None);
}

TEST_MAIN_BEGIN
    if (!loopback::there()) return 77;
    RUN(read_back);
    RUN(inherited);
    RUN(closing_does_not_wait);
    RUN(reused_port);
TEST_MAIN_END
