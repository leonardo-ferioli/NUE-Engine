// Which addresses the guest's network has, and which of them mean something on the host.
#pragma once
#include "nue_legacy/host_sockets/socket.hpp"

#include <span>

namespace nue::legacy::gamecube::usernet {

using host_sockets::Address;
using host_sockets::Reach;

struct Place {
    Reach reach = Reach::Machine;
    uint32_t guest = 0x0A000002, mask = 0xFFFFFF00, gateway = 0x0A000001;        // 10.0.0.2, /24, 10.0.0.1
    uint32_t host = 0;                                       // the host's own address in its network, which is the guest's too; 0: the network is only ours, and its gateway is this machine

    Address outside(uint32_t address, uint16_t port) const;  // where a packet to this address of the guest's network goes
    uint32_t inside(const Address& from) const;              // who the guest sees behind it
    bool is_broadcast(uint32_t address) const;               // everybody's, or that of the guest's network
    uint32_t broadcast() const;                              // the host's address for everybody near
};

// With Reach::Machine the network is ours. Farther, the guest takes the host's own address: games tell each other their addresses inside their packets, and theirs has to
// be the one that the packets come from.
Place choose(Reach reach, std::span<const host_sockets::Interface> interfaces);

}  // namespace nue::legacy::gamecube::usernet
