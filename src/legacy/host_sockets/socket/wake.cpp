// The socket that ends a poll().
#include "nue_legacy/host_sockets/wake.hpp"

#include <utility>

namespace nue::legacy::host_sockets {

// A datagram socket connected to itself: nobody else can wake it, and it needs nothing that a system has and another has not.
Waker::Waker() {
    Socket s = Socket::open(Type::Datagram, false, Reach::Machine);
    Address own;
    if (s.bind(Address::ipv4(0x7F000001)) == Error::None && s.local(own) == Error::None && s.connect(own) == Error::None) socket_ = std::move(s);
}
void Waker::wake() {
    static constexpr uint8_t kByte[1] = {};
    size_t sent;
    socket_.send(kByte, 0, sent);                           // no room: as many are there already
}
void Waker::clear() {
    uint8_t room[1];
    size_t received;
    while (socket_.receive(room, 0, received) == Error::None) {}
}

}  // namespace nue::legacy::host_sockets
