// What the tests of sockets share: a look at whether this machine has a loopback network at all, two connected streams, and waiting that gives up.
#pragma once
#include "check_text.hpp"
#include "nue_legacy/host_sockets/socket.hpp"

#include <algorithm>
#include <chrono>
#include <string>
#include <string_view>

namespace loopback {
using namespace nue::legacy::host_sockets;
constexpr uint32_t kHere = 0x7F000001;
constexpr int32_t kLong = 10000;                            // milliseconds until a test stops believing

// For main(): `if (!loopback::there()) return 77;`
inline bool there() {
    Error e;
    Socket s = Socket::open(Type::Datagram, false, Reach::Machine, &e);
    if (e == Error::None) e = s.bind(Address::ipv4(kHere));
    if (e != Error::None) std::printf("skipped: no loopback network here (%s)\n", name(e));
    return e == Error::None;
}
// Whether IPv6 has one as well: a machine may do without.
inline bool there_v6() {
    Address a;
    parse("::1", a);
    Socket s = Socket::open(Type::Datagram, true, Reach::Machine);
    const bool yes = s.is_open() && s.bind(a) == Error::None;
    if (!yes) std::printf("  no IPv6 here: left out\n");
    return yes;
}

inline std::span<const uint8_t> bytes(std::string_view s) { return {reinterpret_cast<const uint8_t*>(s.data()), s.size()}; }
inline uint32_t ready(const Socket& s, uint32_t wanted, int32_t milliseconds = kLong) {
    Poll p{&s, wanted};
    poll({&p, 1}, milliseconds);
    return p.ready;
}

class Watch {                                               // milliseconds since it was made
public:
    int64_t operator()() const { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start_).count(); }
private:
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
};

inline Error send_all(Socket& s, std::string_view text) {
    while (!text.empty()) {
        size_t n = 0;
        const Error e = s.send(bytes(text), 0, n);
        if (e == Error::WouldBlock) { if (!ready(s, kWrite)) return Error::TimedOut; continue; }
        if (e != Error::None) return e;
        text.remove_prefix(n);
    }
    return Error::None;
}
// Up to `most` bytes; fewer when the other side ends (`end` then says None) or something goes wrong (`end` says what).
inline std::string read(Socket& s, size_t most, Error* end = nullptr) {
    std::string text;
    if (end) *end = Error::None;
    while (text.size() < most) {
        uint8_t room[4096];
        size_t n = 0;
        const Error e = s.receive({room, std::min(sizeof room, most - text.size())}, 0, n);
        if (e == Error::WouldBlock && ready(s, kRead)) continue;
        if (e != Error::None && end) *end = e;
        if (e != Error::None || !n) break;
        text.append(reinterpret_cast<const char*>(room), n);
    }
    return text;
}

// An address of this machine where nobody listens.
inline Address nobody() {
    Socket s = Socket::open(Type::Stream, false, Reach::Machine);
    s.bind(Address::ipv4(kHere));
    Address a;
    s.local(a);
    return a;
}

inline Socket listening(Address& at, Reach reach = Reach::Machine, bool v6 = false) {
    Socket s = Socket::open(Type::Stream, v6, reach);
    Address own = Address::ipv4(kHere);
    if (v6) parse("::1", own);
    CHECK(s.bind(own) == Error::None);
    CHECK(s.listen(16) == Error::None);
    CHECK(s.local(at) == Error::None && at.port);
    return s;
}
inline Socket accepted(Socket& listener, Address& from) {
    Socket s;
    Error e = Error::WouldBlock;
    while (e == Error::WouldBlock && ready(listener, kRead)) e = listener.accept(s, from);
    CHECK(e == Error::None && s.is_open());
    return s;
}

struct Pair {                                               // a connection: `a` asked for it, `b` was accepted
    Address at, from;
    Socket listener, a, b;
    explicit Pair(Option option = Option::Linger, int32_t value = -1) : listener(listening(at)) {       // an option that the listener has
        CHECK(listener.set(option, value) == Error::None);
        a = Socket::open(Type::Stream, false, Reach::Machine);
        const Error e = a.connect(at);
        CHECK(e == Error::InProgress || e == Error::None);
        b = accepted(listener, from);
        CHECK(ready(a, kWrite) & kWrite);
        CHECK(a.take_error() == Error::None);
    }
};

}  // namespace loopback
