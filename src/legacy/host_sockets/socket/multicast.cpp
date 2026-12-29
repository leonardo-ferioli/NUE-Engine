// Groups. Joining one sends a packet to the router, so with Reach::Machine the host never hears of it: the guest is alone in its group.
#include "system/platform.hpp"

#include <cstring>

namespace nue::legacy::host_sockets {
namespace {
#if defined(IPV6_JOIN_GROUP)
constexpr int kJoin6 = IPV6_JOIN_GROUP, kLeave6 = IPV6_LEAVE_GROUP;
#else
constexpr int kJoin6 = IPV6_ADD_MEMBERSHIP, kLeave6 = IPV6_DROP_MEMBERSHIP;
#endif

template <class T> Error write(intptr_t fd, int level, int name, const T& value) {
    return ::setsockopt(host::Fd(fd), level, name, reinterpret_cast<const char*>(&value), sizeof value) ? host::last_error() : Error::None;
}

Error membership(intptr_t fd, bool v6, const Address& group, const Address& interface_address, bool join) {
    if (v6) {
        ipv6_mreq m{};
        std::memcpy(&m.ipv6mr_multiaddr, group.bytes.data(), 16);
        m.ipv6mr_interface = interface_address.scope;
        return write(fd, IPPROTO_IPV6, join ? kJoin6 : kLeave6, m);
    }
    ip_mreq m{};
    std::memcpy(&m.imr_multiaddr, group.bytes.data(), 4);
    std::memcpy(&m.imr_interface, interface_address.bytes.data(), 4);
    return write(fd, IPPROTO_IP, join ? IP_ADD_MEMBERSHIP : IP_DROP_MEMBERSHIP, m);
}

Error check(const Socket& s, bool v6, const Address& group, const Address& interface_address) {
    if (!s.is_open()) return Error::NotSocket;
    if (s.type() != Type::Datagram) return Error::NotSupported;
    if (group.v6 != v6 || interface_address.v6 != v6) return Error::FamilyNotSupported;
    return group.is_multicast() ? Error::None : Error::Invalid;
}
}  // namespace

Error Socket::join(const Address& group, const Address& interface_address) {
    if (const Error e = check(*this, v6_, group, interface_address); e != Error::None) return e;
    return reach_ == Reach::Machine ? Error::None : membership(fd_, v6_, group, interface_address, true);
}
Error Socket::leave(const Address& group, const Address& interface_address) {
    if (const Error e = check(*this, v6_, group, interface_address); e != Error::None) return e;
    return reach_ == Reach::Machine ? Error::None : membership(fd_, v6_, group, interface_address, false);
}

Error Socket::send_multicast_through(const Address& interface_address) {
    if (!is_open()) return Error::NotSocket;
    if (type_ != Type::Datagram) return Error::NotSupported;
    if (interface_address.v6 != v6_) return Error::FamilyNotSupported;
    if (reach_ == Reach::Machine) return Error::None;
    if (v6_) return write(fd_, IPPROTO_IPV6, IPV6_MULTICAST_IF, interface_address.scope);
    in_addr own;
    std::memcpy(&own, interface_address.bytes.data(), 4);
    return write(fd_, IPPROTO_IP, IP_MULTICAST_IF, own);
}

}  // namespace nue::legacy::host_sockets
