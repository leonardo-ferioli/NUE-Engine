#include "usernet/tcp/tcp.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::gamecube::usernet {
using host_sockets::Error;
using host_sockets::Socket;
namespace {
constexpr size_t kMost = 128;
}  // namespace

void Tcp::listen(uint16_t port) {
    if (std::any_of(doors_.begin(), doors_.end(), [&](const Door& d) { return d.port == port; })) return;
    Error e;
    Door door{port, Socket::open(host_sockets::Type::Stream, false, link_.place().reach, &e)};
    if (e == Error::None) door.socket.set(host_sockets::Option::ReuseAddress, 1);
    if (e == Error::None) e = door.socket.bind(Address::ipv4(0, port));
    if (e == Error::None) e = door.socket.listen(8);
    if (e != Error::None) {
        GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: TCP port %u of this machine cannot be the game's: %s", unsigned(port), host_sockets::name(e));
        return;
    }
    doors_.push_back(std::move(door));
}

void Tcp::from_guest(const Packet& packet) {
    Segment s;
    const Look look = look_at(packet, s);
    if (look != Look::Good) {
        if (link_.seen().first(kSeenTcp | 0x10 | uint32_t(look))) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: a TCP segment of the guest %s: dropped", look == Look::Cut ? "is cut" : "has a wrong checksum");
        return;
    }
    if (link_.place().is_broadcast(packet.to) || packet.to >> 28 == 0xE) return;             // there is no TCP with more than one
    const Connection::Ends ends{packet.to, s.to, s.from};
    auto c = std::find_if(connections_.begin(), connections_.end(), [&](const Connection& x) { return x.ends() == ends; });
    const bool asks = (s.flags & (kSyn | kAck | kRst | kFin)) == kSyn;
    if (c != connections_.end() && asks && !c->began_with(s.sequence)) {         // the guest has forgotten the old one
        c->reset();
        connections_.erase(c);
        c = connections_.end();
    }
    if (c != connections_.end()) {
        c->take(s);
    } else if (!asks) {
        return strange(s, packet);
    } else if (connections_.size() >= kMost) {
        if (link_.seen().first(kSeenTcp | 3)) GAMECUBE_NET_LOG(NUE_LOG_ERROR, "network: the game has %u TCP connections and wants another: refused", unsigned(kMost));
        return strange(s, packet);
    } else {
        c = connections_.emplace(connections_.end(), link_, ends);
        c->ask(s);
    }
    if (c->over()) connections_.erase(c);
}

// Nobody knows that connection: the guest gets a reset, unless it is one itself.
void Tcp::strange(const Segment& segment, const Packet& packet) {
    if (segment.flags & kRst) return;
    Segment s;
    s.from = segment.to;
    s.to = segment.from;
    if (segment.flags & kAck) {
        s.flags = kRst;
        s.sequence = segment.acknowledged;
    } else {
        s.flags = kRst | kAck;
        s.acknowledged = segment.sequence + segment.length();
    }
    link_.send(packet.to, packet.from, kTcp, write(s, packet.to, packet.from));
}

void Tcp::accept(Door& door) {
    while (connections_.size() < kMost) {                    // the others wait at the door
        Socket socket;
        Address from;
        const Error e = door.socket.accept(socket, from);
        if (e == Error::WouldBlock) return;
        if (e != Error::None) {
            if (link_.seen().first(kSeenTcp | 0x200 | uint32_t(e))) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: nobody can come in at TCP port %u: %s", unsigned(door.port), host_sockets::name(e));
            return;
        }
        const Connection::Ends ends{link_.place().inside(from), from.port, door.port};
        connections_.remove_if([&](const Connection& c) { return c.ends() == ends; });       // the other side has used its port again, so the old one is dead
        connections_.emplace_back(link_, ends).offer(std::move(socket));
    }
}

void Tcp::pump() {
    if (link_.guest()) for (Door& d : doors_) accept(d);
    for (Connection& c : connections_) c.pump();
    connections_.remove_if([](const Connection& c) { return c.over(); });
}

void Tcp::reset() {
    for (Connection& c : connections_) c.reset();
    connections_.clear();
}

}  // namespace nue::legacy::gamecube::usernet
