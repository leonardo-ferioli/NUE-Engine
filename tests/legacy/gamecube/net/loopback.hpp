// The other side of the guest's packets: sockets of this machine, on its loopback network.
#pragma once
#include "nue_legacy/host_sockets/socket.hpp"
#include "nue_test.h"

#include <cstdio>
#include <string>
#include <string_view>

namespace loopback {
using namespace nue::legacy::host_sockets;
constexpr uint32_t kHere = 0x7F000001;
constexpr int32_t kLong = 10000;                             // milliseconds until a test stops believing

inline bool there() {                                        // for main(): without it the test has nothing to say
    Error e;
    Socket s = Socket::open(Type::Datagram, false, Reach::Machine, &e);
    if (e == Error::None) e = s.bind(Address::ipv4(kHere));
    if (e != Error::None) std::printf("skipped: no loopback network here (%s)\n", name(e));
    return e == Error::None;
}
inline uint32_t ready(const Socket& s, uint32_t wanted, int32_t milliseconds = kLong) {
    Poll p{&s, wanted};
    poll({&p, 1}, milliseconds);
    return p.ready;
}
inline Socket open(Type type, uint16_t& port) {              // at a free port of the loopback; a stream listens
    Socket s = Socket::open(type, false, Reach::Machine);
    CHECK(s.bind(Address::ipv4(kHere)) == Error::None);
    if (type == Type::Stream) CHECK(s.listen(8) == Error::None);
    Address a;
    CHECK(s.local(a) == Error::None && a.port);
    port = a.port;
    return s;
}
inline uint16_t free_port(Type type) {                       // where nobody listens
    uint16_t port = 0;
    open(type, port);
    return port;
}
inline std::string hear(Socket& s, Address& from) {          // one datagram
    uint8_t room[65536];
    size_t n = 0;
    Error e = Error::WouldBlock;
    while (e == Error::WouldBlock && ready(s, kRead)) e = s.receive(room, 0, n, &from);
    CHECK(e == Error::None);
    return std::string(reinterpret_cast<const char*>(room), n);
}
inline void say(Socket& s, std::string_view text, const Address* to = nullptr) {
    size_t n = 0;
    CHECK(s.send({reinterpret_cast<const uint8_t*>(text.data()), text.size()}, 0, n, to) == Error::None);
    CHECK_EQ(n, text.size());
}

}  // namespace loopback
