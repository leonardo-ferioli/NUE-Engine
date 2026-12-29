#include "usernet/network.hpp"
#include "usernet/dhcp.hpp"
#include "usernet/igmp.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::gamecube::usernet {
namespace {
enum : uint32_t { kFrameHeader = 14, kIpHeader = 20, kEtherIp = 0x0800, kEtherArp = 0x0806 };
constexpr Mac kEverybody = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
constexpr size_t kMostWaiting = 512;                         // answers do not ask for room()
constexpr uint8_t kHops = 64;
const char* text(Look look) {
    switch (look) {
    case Look::Good: return "is good";
    case Look::NotIp: return "is of another version";
    case Look::Cut: return "is cut";
    case Look::Checksum: return "has a wrong checksum";
    }
    return "?";
}
}  // namespace

Network::Network(dol::Clock& clock, const Place& place, std::span<const uint16_t> udp, std::span<const uint16_t> tcp)
    : clock_(clock), place_(place), icmp_(*this), udp_(*this), dns_(*this), tcp_(*this) {
    for (const uint16_t p : udp) udp_.listen(p);
    for (const uint16_t p : tcp) tcp_.listen(p);
}

void Network::complain(uint32_t key, const char* what, Look look) {
    if (seen_.first(key)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: %s of the guest %s: dropped", what, text(look));
}

void Network::reset() {
    queue_.clear();
    fragments_.clear();
    icmp_.reset();
    udp_.reset();
    dns_.reset();
    tcp_.reset();
    guest_ = 0;
    known_ = false;
}
void Network::taken() {
    if (!queue_.empty()) queue_.pop_front();
}
void Network::pump() {
    icmp_.pump();
    dns_.pump();
    udp_.pump();
    tcp_.pump();
}

// ---- To the guest.

void Network::push(const Mac& to, uint16_t type, View first, View second) {
    if (queue_.size() >= kMostWaiting) {
        if (seen_.first(kSeenFrame | 1)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: the game takes no frames, and %u wait: the next ones are lost", unsigned(kMostWaiting));
        return;
    }
    Bytes frame;
    frame.reserve(kFrameHeader + first.size() + second.size());
    put(frame, to);
    put(frame, kMac);
    put16(frame, type);
    put(frame, first);
    put(frame, second);
    queue_.push_back(std::move(frame));
}

void Network::send(uint32_t from, uint32_t to, uint8_t protocol, View data) {
    constexpr size_t kPiece = (kMtu - kIpHeader) / 8 * 8;    // pieces begin at multiples of 8
    const Mac& mac = known_ && !place_.is_broadcast(to) ? guest_mac_ : kEverybody;
    const uint16_t id = ++id_;
    size_t at = 0;
    do {
        const View piece = data.subspan(at, std::min(data.size() - at, data.size() <= kMtu - kIpHeader ? data.size() : kPiece));
        const bool more = at + piece.size() < data.size();
        Bytes h;
        h.reserve(kIpHeader);
        put8(h, 0x45);
        put8(h, 0);
        put16(h, uint32_t(kIpHeader + piece.size()));
        put16(h, id);
        put16(h, uint32_t(at / 8) | (more ? 0x2000 : 0));
        put8(h, kHops);
        put8(h, protocol);
        put16(h, 0);
        put32(h, from);
        put32(h, to);
        set16(&h[10], checksum(sum(h)));
        push(mac, kEtherIp, h, piece);
        at += piece.size();
    } while (at < data.size());
}

// ---- From the guest.

void Network::transmit(std::span<const uint8_t> frame) {
    if (frame.size() < kFrameHeader) return;
    if (!(frame[6] & 1)) {
        std::copy_n(&frame[6], 6, guest_mac_.begin());
        known_ = true;
    }
    const uint32_t type = get16(&frame[12]);
    if (type == kEtherIp) return take_ip(frame.subspan(kFrameHeader));
    if (type == kEtherArp) return take_arp(frame.subspan(kFrameHeader));
    if (!seen_.first(kSeenFrame | (type < 0x600 ? 2 : type))) return;
    if (type < 0x600) GAMECUBE_NET_LOG(NUE_LOG_INFO, "network: frames of IEEE 802.3 (IPX and the like) go nowhere");
    else GAMECUBE_NET_LOG(NUE_LOG_INFO, "network: frames of type %04X go nowhere: only IPv4 and ARP are known", unsigned(type));
}

void Network::take_arp(View bytes) {
    Arp a;
    if (!arp(bytes, a)) {
        if (seen_.first(kSeenFrame | 3)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: the guest asks something over ARP that is not about IPv4");
        return;
    }
    if (a.sender) guest_ = a.sender;
    if (a.answered) push(guest_mac_, kEtherArp, a.answer);
}

void Network::take_ip(View bytes) {
    Packet p;
    if (const Look look = look_at(bytes, p); look != Look::Good) return complain(kSeenIp | uint32_t(look), "an IP packet", look);
    if (p.whole()) return take(p);
    if (const Packet* whole = fragments_.add(p)) take(*whole);
}

void Network::take(const Packet& p) {
    if (p.from && p.from != 0xFFFFFFFF && p.from >> 28 != 0xE) guest_ = p.from;       // whoever gave it: a console may be set up by hand
    if (!p.to || p.to >> 24 == 127 || (p.to == guest_ && p.from)) {
        if (seen_.first(kSeenIp | 0x100)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: the guest sends packets to itself (%08X): dropped", unsigned(p.to));
        return;
    }
    switch (p.protocol) {
    case kIcmp: return icmp_.from_guest(p);
    case kTcp: return tcp_.from_guest(p);
    case kUdp: return take_udp(p);
    case kIgmp:
        if (!igmp(p.data, [this](uint32_t address, bool in) { udp_.group(address, in); }) && seen_.first(kSeenIgmp)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: an IGMP message of the guest is not understood");
        return;
    default:
        if (seen_.first(kSeenIp | 0x200 | p.protocol)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: IP protocol %u goes nowhere", unsigned(p.protocol));
    }
}

void Network::take_udp(const Packet& p) {
    Datagram d;
    if (const Look look = look_at(p, d); look != Look::Good) return complain(kSeenUdp | 0x10 | uint32_t(look), "a UDP datagram", look);
    if (d.to == kDhcpServer) {
        DhcpAnswer answer;
        const Dhcp said = dhcp(d.data, place_, answer);
        if (said == Dhcp::Answered) send_datagram(*this, place_.gateway, kDhcpServer, answer.to, kDhcpClient, answer.message);
        else if (said == Dhcp::Strange && seen_.first(kSeenDhcp)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: a DHCP message of the guest is not understood");
        return;
    }
    if (d.to == kDnsPort && p.to == place_.gateway) return dns_.from_guest(d.from, d.data);
    udp_.from_guest(p, d);
}

}  // namespace nue::legacy::gamecube::usernet
