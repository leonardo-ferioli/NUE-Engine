#include "usernet/icmp.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::gamecube::usernet {
namespace {
enum : uint8_t { kEchoReply = 0, kUnreachable = 3, kEcho = 8 };
constexpr size_t kMostAsked = 16;
constexpr uint32_t kPatience = 5000;                         // milliseconds
void send(Link& link, uint32_t from, Bytes& message) {       // with its checksum, whose place is still 0
    set16(&message[2], checksum(sum(message)));
    link.send(from, link.guest(), kIcmp, message);
}
}  // namespace

void send_unreachable(Link& link, Unreachable what, uint32_t from, View header, View data) {
    Bytes m = {kUnreachable, uint8_t(what), 0, 0, 0, 0, 0, 0};
    put(m, header);
    put(m, data.first(std::min<size_t>(data.size(), 8)));
    send(link, from, m);
}

void Icmp::from_guest(const Packet& packet) {
    const View m = packet.data;
    if (m.size() < 8 || checksum(sum(m))) {
        if (link_.seen().first(kSeenIcmp | 0x100)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: an ICMP message of the guest is cut or its checksum is wrong: dropped");
        return;
    }
    if (m[0] != kEcho) {                                     // for instance that the game does not listen to a port. UDP has nobody to tell that to
        if (link_.seen().first(kSeenIcmp | m[0])) GAMECUBE_NET_LOG(NUE_LOG_INFO, "network: ICMP messages of type %u from the guest go nowhere", unsigned(m[0]));
        return;
    }
    if (asked_.size() == kMostAsked) asked_.pop_front();
    Asked a;
    a.to = packet.to;
    a.header.assign(packet.header.begin(), packet.header.end());
    a.message.assign(m.begin(), m.end());
    a.ping = host_sockets::ping(link_.place().outside(packet.to, 0), m.subspan(8), kPatience, link_.place().reach);
    asked_.push_back(std::move(a));
    pump();                                                  // this machine answers at once
}

void Icmp::pump() {
    for (auto a = asked_.begin(); a != asked_.end();) {
        if (a->ping && !a->ping->done()) { ++a; continue; }
        if (a->ping) answer(*a);
        a = asked_.erase(a);
    }
}

void Icmp::answer(const Asked& asked) {
    using host_sockets::Error;
    const host_sockets::Echo& echo = asked.ping->result();
    if (echo.error == Error::None) {
        Bytes m = asked.message;                             // the same number, the same data
        m[0] = kEchoReply;
        set16(&m[2], 0);
        send(link_, asked.to, m);
    } else if (echo.error == Error::NetworkUnreachable || echo.error == Error::HostUnreachable) {
        send_unreachable(link_, echo.error == Error::HostUnreachable ? kHost : kNet, link_.place().gateway, asked.header, asked.message);
    }                                                        // and nobody says that nobody answered
}

}  // namespace nue::legacy::gamecube::usernet
