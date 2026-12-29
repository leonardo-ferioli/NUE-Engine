// Waiting: every direction, with a limit, with sockets that are not there, and until another thread says so.
#include "loopback.hpp"
#include "nue_legacy/host_sockets/wake.hpp"
#include "system/platform.hpp"

#include <thread>
#include <vector>

using namespace loopback;

TEST_CASE(limits) {
    Pair p;
    Poll quiet{&p.b, kRead | kUrgent};
    const Watch watch;
    CHECK_EQ(poll({&quiet, 1}, 60), size_t(0));
    CHECK(watch() >= 60 && watch() < 5000);
    CHECK_EQ(quiet.ready, 0u);
    const Watch look;
    for (int i = 0; i < 100; ++i) CHECK_EQ(poll({&quiet, 1}, 0), size_t(0));
    CHECK(look() < 1000);
    const Watch nothing;
    CHECK_EQ(poll({}, 30), size_t(0));
    CHECK(nothing() >= 30);
    CHECK_EQ(poll({}, -1), size_t(0));                      // there is nothing that could happen
}

TEST_CASE(directions) {
    Pair p;
    CHECK_EQ(ready(p.a, kRead | kWrite), uint32_t(kWrite));
    CHECK_EQ(ready(p.a, kRead, 0), 0u);                     // what was not asked for is not said
    CHECK(send_all(p.b, "x") == Error::None);
    CHECK_EQ(ready(p.a, kRead), uint32_t(kRead));
    CHECK_EQ(ready(p.a, kRead | kWrite), uint32_t(kRead | kWrite));
    CHECK_EQ(read(p.a, 1).size(), size_t(1));
    CHECK_EQ(ready(p.a, kRead, 0), 0u);
    CHECK(p.b.shut_down(Side::Send) == Error::None);
    CHECK_EQ(ready(p.a, kRead), uint32_t(kRead));           // the end counts as something to read
    CHECK_EQ(ready(p.a, kWrite) & kWrite, uint32_t(kWrite));
    // A listener is ready to read when somebody knocks.
    Address at, from;
    Socket listener = listening(at), s = Socket::open(Type::Stream, false, Reach::Machine);
    CHECK_EQ(ready(listener, kRead, 0), 0u);
    s.connect(at);
    CHECK_EQ(ready(listener, kRead), uint32_t(kRead));
    accepted(listener, from);
    CHECK_EQ(ready(listener, kRead, 0), 0u);
}

TEST_CASE(no_room) {
    Pair p;
    const std::string much(65536, 'x');
    size_t sent = 0, n = 0;
    for (int still = 0; still < 3;) {                       // the system moves bytes along while we look, so one refusal is not the end
        const Error e = p.a.send(bytes(much), 0, n);
        sent += n;
        if (e == Error::None) { still = 0; continue; }
        CHECK(e == Error::WouldBlock);
        if (!ready(p.a, kWrite, 50)) ++still; else still = 0;
    }
    CHECK_EQ(ready(p.a, kWrite, 0), 0u);
    CHECK_EQ(read(p.b, sent).size(), sent);
    CHECK_EQ(ready(p.a, kWrite), uint32_t(kWrite));
}

TEST_CASE(not_open) {
    Pair p;
    const Socket closed;
    Poll all[] = {{&p.a, kRead}, {&closed, kRead}, {nullptr, kWrite}, {&p.b, kWrite}};
    CHECK_EQ(poll(all, -1), size_t(3));                     // at once, and the others are looked at as well
    CHECK(all[0].ready == 0 && all[1].ready == kFailed && all[2].ready == kFailed && all[3].ready == kWrite);
    // A stream that does nothing yet never becomes ready, whatever the system thinks of it.
    const Socket fresh = Socket::open(Type::Stream, false, Reach::Machine);
    const Watch watch;
    CHECK_EQ(ready(fresh, kRead | kWrite | kUrgent, 30), 0u);
    CHECK(watch() >= 30);
    CHECK_EQ(ready(fresh, kRead | kWrite, -1), 0u);
}

TEST_CASE(refused) {                                        // which WSAPoll kept for itself until Windows 10 2004
    Socket s = Socket::open(Type::Stream, false, Reach::Machine);
    if (s.connect(nobody()) != Error::InProgress) return;
    CHECK_EQ(ready(s, kWrite, -1), uint32_t(kWrite | kFailed));
#if defined(_WIN32)
    CHECK(host::connect_failed(host::Fd(s.native())));      // so the way around it works even where it is not needed
#endif
    CHECK(s.take_error() == Error::ConnectionRefused);
    Pair p;
    CHECK(!host::connect_failed(host::Fd(p.a.native())));
}

TEST_CASE(many) {                                           // more than the 64 that select() takes on Windows
    std::vector<Socket> sockets;
    std::vector<Poll> all;
    Address last;
    for (int i = 0; i < 200; ++i) {
        sockets.push_back(Socket::open(Type::Datagram, false, Reach::Machine));
        CHECK(sockets.back().bind(Address::ipv4(kHere)) == Error::None);
    }
    for (const Socket& s : sockets) all.push_back({&s, kRead});
    CHECK_EQ(poll(all, 0), size_t(0));
    sockets[150].local(last);
    size_t n;
    CHECK(sockets[3].send(bytes("x"), 0, n, &last) == Error::None);
    CHECK_EQ(poll(all, kLong), size_t(1));
    for (size_t i = 0; i < all.size(); ++i) CHECK_EQ(all[i].ready, i == 150 ? uint32_t(kRead) : 0u);
}

TEST_CASE(woken) {
    Pair p;
    Waker waker;
    CHECK(waker.is_open());
    Poll both[] = {{&p.a, kRead}, {&waker.socket(), kRead}};
    CHECK_EQ(poll(both, 0), size_t(0));
    std::thread other([&] { std::this_thread::sleep_for(std::chrono::milliseconds(50)); waker.wake(); });
    CHECK_EQ(poll(both, -1), size_t(1));                    // would last for ever
    other.join();
    CHECK(both[0].ready == 0 && both[1].ready == kRead);
    CHECK_EQ(poll(both, -1), size_t(1));                    // until somebody clears it
    waker.clear();
    CHECK_EQ(poll(both, 0), size_t(0));
    for (int i = 0; i < 1000; ++i) waker.wake();            // however often, and before anybody waits
    CHECK_EQ(poll(both, -1), size_t(1));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));        // the last ones may still be under way
    waker.clear();
    CHECK_EQ(poll(both, 20), size_t(0));
    waker.wake();
    CHECK_EQ(poll(both, -1), size_t(1));
}

TEST_MAIN_BEGIN
    if (!loopback::there()) return 77;
    RUN(limits);
    RUN(directions);
    RUN(no_room);
    RUN(not_open);
    RUN(refused);
    RUN(many);
    RUN(woken);
TEST_MAIN_END
