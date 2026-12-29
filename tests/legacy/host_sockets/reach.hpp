// What the tests about distances share.
#pragma once
#include "loopback.hpp"

namespace loopback {

inline Address at(const char* text, uint16_t port = 80) { Address a; CHECK(parse(text, a)); a.port = port; return a; }

inline void does_not_leave(const Address& to, Reach reach) {
    const auto untouched = [](const Socket& s) { Address a; return s.local(a) == Error::None && a.port == 0; };       // the system never heard of it
    Socket stream = Socket::open(Type::Stream, to.v6, reach), datagram = Socket::open(Type::Datagram, to.v6, reach);
    CHECK(stream.is_open() && datagram.is_open());
    CHECK(stream.connect(to) == Error::NetworkUnreachable && untouched(stream));
    CHECK(datagram.set(Option::Broadcast, 1) == Error::None);
    size_t n = 9;
    CHECK(datagram.send(bytes("x"), 0, n, &to) == Error::NetworkUnreachable && n == 0 && untouched(datagram));
    CHECK(datagram.connect(to) == Error::NetworkUnreachable && untouched(datagram));
    CHECK(datagram.send(bytes("x"), 0, n) == Error::AddressRequired);
}

}  // namespace loopback
