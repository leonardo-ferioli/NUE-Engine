// Datagram sockets with a port, and a word for sending and receiving one datagram.
#pragma once
#include "loopback.hpp"

#include <vector>

namespace loopback {

struct Bound {
    Socket s;
    Address at;
    explicit Bound(bool v6 = false) : s(Socket::open(Type::Datagram, v6, Reach::Machine)) {
        Address own = Address::ipv4(kHere);
        if (v6) parse("::1", own);
        CHECK(s.bind(own) == Error::None && s.local(at) == Error::None && at.port);
    }
};
inline Error put(Socket& s, std::string_view text, const Address* to = nullptr) {
    size_t n = 0;
    const Error e = s.send(bytes(text), 0, n, to);
    CHECK(e != Error::None || n == text.size());
    return e;
}
inline std::string take(Socket& s, size_t room = 100, Error* error = nullptr, Address* from = nullptr, uint32_t flags = 0) {
    std::vector<uint8_t> data(room);
    size_t n = 0;
    Error e = Error::WouldBlock;
    while (e == Error::WouldBlock && ready(s, kRead)) e = s.receive(data, flags, n, from);
    if (error) *error = e; else CHECK(e == Error::None);
    return {reinterpret_cast<const char*>(data.data()), n};
}

}  // namespace loopback
