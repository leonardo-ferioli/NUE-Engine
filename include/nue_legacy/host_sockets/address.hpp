// Addresses of the network as the consoles' network modules pass them around, in no console's layout, and how far a guest may go.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace nue::legacy::host_sockets {

// How far the guest's packets may go. What is farther answers as on a machine without that network. The default everywhere: Machine.
enum class Reach : uint32_t {
    Machine,                                        // only this one: nothing listens outside, so no firewall asks
    LocalNetwork,                                   // private, link-local, multicast and broadcast addresses too
    Internet,                                       // everything, and the system's resolver for names
};

struct Address {
    bool v6 = false;
    std::array<uint8_t, 16> bytes{};                // network order; IPv4: the first four
    uint16_t port = 0;                              // of the host's byte order
    uint32_t scope = 0;

    static constexpr Address ipv4(uint32_t address, uint16_t port = 0) {       // 0x7F000001 is this machine
        Address a;
        a.bytes = {uint8_t(address >> 24), uint8_t(address >> 16), uint8_t(address >> 8), uint8_t(address)};
        a.port = port;
        return a;
    }
    constexpr uint32_t ipv4() const { return uint32_t(bytes[0]) << 24 | uint32_t(bytes[1]) << 16 | uint32_t(bytes[2]) << 8 | bytes[3]; }
    bool operator==(const Address&) const = default;
};
bool reachable(const Address& address, Reach reach);
bool parse(std::string_view text, Address& out);    // "192.168.1.2", "::1": no names, no short forms
std::string text(const Address& address);           // without the port

}  // namespace nue::legacy::host_sockets
