// The network that the Broadband Adapter is plugged into. It is made of frames on the guest's side and of the host's sockets on the other; nothing of it needs a
// driver, rights or a thread. Everything happens when the guest sends something and when pump() is called.
#pragma once
#include "broadband/wire.hpp"
#include "usernet/arp.hpp"
#include "usernet/dns.hpp"
#include "usernet/fragments.hpp"
#include "usernet/icmp.hpp"
#include "usernet/tcp/tcp.hpp"
#include "usernet/udp.hpp"

#include <deque>

namespace nue::legacy::gamecube::usernet {

class Network final : public bba::Wire, private Link {
public:
    // `udp` and `tcp`: ports of the host that are the guest's from the beginning.
    Network(dol::Clock& clock, const Place& place, std::span<const uint16_t> udp = {}, std::span<const uint16_t> tcp = {});
    void transmit(std::span<const uint8_t> frame) override;
    std::span<const uint8_t> waiting() override { return queue_.empty() ? std::span<const uint8_t>() : std::span<const uint8_t>(queue_.front()); }
    void taken() override;
    void reset() override;                                   // connections end, ports close, the guest is unknown again
    void pump();
private:
    void send(uint32_t from, uint32_t to, uint8_t protocol, View data) override;
    bool room() const override { return queue_.size() < 64; }
    const Place& place() const override { return place_; }
    uint32_t guest() const override { return guest_; }
    dol::Clock& clock() override { return clock_; }
    Seen& seen() override { return seen_; }

    void push(const Mac& to, uint16_t type, View first, View second = {});
    void take_arp(View bytes);
    void take_ip(View bytes);
    void take(const Packet& packet);
    void take_udp(const Packet& packet);
    void complain(uint32_t key, const char* what, Look look);

    dol::Clock& clock_;
    Place place_;
    Seen seen_;
    std::deque<Bytes> queue_;                                // frames for the guest
    uint32_t guest_ = 0;
    Mac guest_mac_{};
    bool known_ = false;                                     // the hardware address of the guest
    uint16_t id_ = 0;
    Fragments fragments_;
    Icmp icmp_;
    Udp udp_;
    Dns dns_;
    Tcp tcp_;
};

}  // namespace nue::legacy::gamecube::usernet
