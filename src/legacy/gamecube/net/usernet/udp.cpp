#include "usernet/udp.hpp"
#include "usernet/icmp.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::gamecube::usernet {
using host_sockets::Error;
using host_sockets::Option;
using host_sockets::Socket;
namespace {
constexpr size_t kMostPorts = 64, kLongest = 65535 - 20 - 8;
constexpr int kAtOnce = 256;                                 // datagrams of one port in one pump()
}  // namespace

Udp::Udp(Link& link) : link_(link), room_(kLongest) {}

void Udp::listen(uint16_t guest) {
    if (port(guest)) return;
    const Port* p = open(guest, true);
    if (!p || p->host != guest) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: UDP port %u of this machine is somebody else's: nobody will find the game there", unsigned(guest));
}

Udp::Port* Udp::port(uint16_t guest) {
    const auto p = std::find_if(ports_.begin(), ports_.end(), [&](const Port& x) { return x.guest == guest; });
    return p == ports_.end() ? nullptr : &*p;
}

Udp::Port* Udp::open(uint16_t guest, bool kept) {
    if (ports_.size() >= kMostPorts) {                       // the one that has been silent for longest
        auto oldest = ports_.end();
        for (auto p = ports_.begin(); p != ports_.end(); ++p) if (!p->kept && (oldest == ports_.end() || p->used < oldest->used)) oldest = p;
        if (oldest == ports_.end()) return nullptr;
        ports_.erase(oldest);
    }
    const Place& place = link_.place();
    Error e;
    Port p;
    p.socket = Socket::open(host_sockets::Type::Datagram, false, place.reach, &e);
    // The same number if it is free: a game that tells others its port tells them this one.
    if (e == Error::None && p.socket.bind(Address::ipv4(0, guest)) != Error::None) e = p.socket.bind(Address::ipv4(0));
    if (e != Error::None) {
        if (link_.seen().first(kSeenUdp | 1)) GAMECUBE_NET_LOG(NUE_LOG_ERROR, "network: no UDP socket for the guest: %s", host_sockets::name(e));
        return nullptr;
    }
    Address local;
    p.socket.local(local);
    p.guest = guest;
    p.host = local.port;
    p.kept = kept;
    p.used = link_.clock().now();
    if (place.host) {
        p.socket.set(Option::Broadcast, 1);
        p.socket.send_multicast_through(Address::ipv4(place.host));
        for (const uint32_t g : groups_) p.socket.join(Address::ipv4(g), Address::ipv4(place.host));
    }
    ports_.push_back(std::move(p));
    return &ports_.back();
}

void Udp::from_guest(const Packet& packet, const Datagram& datagram) {
    const Place& place = link_.place();
    const bool to_all = place.is_broadcast(packet.to), to_group = packet.to >> 28 == 0xE;
    if (to_all && !place.host) {                             // nobody else is in this network
        if (link_.seen().first(kSeenUdp | 2)) GAMECUBE_NET_LOG(NUE_LOG_INFO, "network: the game calls everybody in its network, where nobody is: its reach is this machine only");
        return;
    }
    Port* p = port(datagram.from);
    if (!p && !(p = open(datagram.from, false))) return;
    p->used = link_.clock().now();
    const Address to = to_all ? Address::ipv4(place.broadcast(), datagram.to) : place.outside(packet.to, datagram.to);
    size_t sent = 0;
    const Error e = p->socket.send(datagram.data, 0, sent, &to);
    if (e == Error::None || e == Error::WouldBlock) return;  // the host has no room: it is lost, as on a network that is full
    if (link_.seen().first(kSeenUdp | 0x100 | uint32_t(e))) GAMECUBE_NET_LOG(NUE_LOG_INFO, "network: a datagram of the game was not sent: %s", host_sockets::name(e));
    if ((e == Error::NetworkUnreachable || e == Error::HostUnreachable) && !to_all && !to_group) send_unreachable(link_, e == Error::HostUnreachable ? kHost : kNet, place.gateway, packet.header, packet.data);
}

void Udp::group(uint32_t address, bool in) {
    const auto at = std::find(groups_.begin(), groups_.end(), address);
    if (in == (at != groups_.end()) || address >> 28 != 0xE) return;
    if (in) groups_.push_back(address);
    else groups_.erase(at);
    const Place& place = link_.place();
    if (!place.host) return;
    for (Port& p : ports_) {
        const Address group = Address::ipv4(address), through = Address::ipv4(place.host);
        const Error e = in ? p.socket.join(group, through) : p.socket.leave(group, through);
        if (e != Error::None && link_.seen().first(kSeenUdp | 3)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: the host does not let the game into group %08X: %s", unsigned(address), host_sockets::name(e));
    }
}

// What a socket sends to everybody comes back to it as well. On a real network a console does not hear itself.
bool Udp::own(const Port& port, const Address& from) const { return link_.place().host && from.ipv4() == link_.place().host && from.port == port.host; }

void Udp::pump() {
    const uint32_t guest = link_.guest();
    if (!guest) return;
    for (Port& p : ports_) {
        for (int i = 0; i < kAtOnce && link_.room(); ++i) {
            size_t n = 0;
            Address from;
            const Error e = p.socket.receive(room_, 0, n, &from);
            if (e == Error::WouldBlock) break;
            if (e != Error::None || own(p, from)) continue;
            p.used = link_.clock().now();
            send_datagram(link_, link_.place().inside(from), from.port, guest, p.guest, View(room_).first(n));
        }
    }
}

void Udp::reset() {
    ports_.remove_if([](const Port& p) { return !p.kept; });
    for (const uint32_t g : std::vector<uint32_t>(groups_)) group(g, false);
}

}  // namespace nue::legacy::gamecube::usernet
