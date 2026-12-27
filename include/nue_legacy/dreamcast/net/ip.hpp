// The network behind the telephone line and behind the network adapters: it takes the IPv4 packets that the program's own TCP/IP code makes and does what they ask with the sockets of this machine. So the module
// that carries the packets (PPP over the modem, Ethernet over an adapter) knows nothing of sockets, and this knows nothing of either.
//
//   auto network = Network::create(bus, options);
//   network->to_guest = [&](std::span<const uint8_t> packet) { ... };
//   network->from_guest(packet);
#pragma once

#include "nue_legacy/host_sockets/address.hpp"
#include "nue_legacy/machine/bus.hpp"

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::dreamcast::net {

// The servers of the games are gone; communities run others. A name, or an address when `name` is empty, that becomes another place.
struct Redirection { std::string name; uint32_t address = 0; std::string to; };

struct NetworkOptions {
    host_sockets::Reach reach = host_sockets::Reach::Machine;      // how far packets may go. The port decides; the default never leaves this machine
    // What the console is told, by IPCP or by DHCP. Addresses as numbers: 0x0A000002 is 10.0.0.2
    uint32_t guest = 0x0A000002, mask = 0xFFFFFF00, gateway = 0x0A000001, name_server = 0x0A000001;
    std::vector<Redirection> redirections;
};

class Network {
public:
    static std::unique_ptr<Network> create(machine::Bus& bus, const NetworkOptions& options = {});             // net/ip
    virtual ~Network() = default;
    virtual const NetworkOptions& options() const = 0;
    virtual void from_guest(std::span<const uint8_t> packet) = 0;  // one IPv4 packet with its header. A wrong one is dropped
    // Packets for the program, on the guest's thread: during from_guest, or when an event of the clock looked at the sockets.
    std::function<void(std::span<const uint8_t> packet)> to_guest;
};

}  // namespace nue::legacy::dreamcast::net
