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

    // An IPv4 address inside an IPv6 one (::ffff:1.2.3.4) counts as the address inside, in these and in reachable().
    bool is_mapped() const;
    Address unmapped() const;                       // that IPv4 address; any other as it is
    bool is_any() const;                            // 0.0.0.0, ::
    bool is_loopback() const;                       // 127.x.x.x, ::1
    bool is_multicast() const;                      // 224.0.0.0 to 239.255.255.255, ff00::/8
    bool is_broadcast() const;                      // 255.255.255.255. That of a network looks like any other address
};
bool reachable(const Address& address, Reach reach);
bool parse(std::string_view text, Address& out);    // "192.168.1.2", "::1", "fe80::1%2": no names, no short forms, no port. false: `out` is as it was
std::string text(const Address& address);           // without the port

}  // namespace nue::legacy::host_sockets
